"""Estado compartilhado do gerador: corpo MakeHuman deformado, esqueleto, pesos, normais.
Sem bpy aqui (testavel com numpy)."""
import json
import os
import numpy as np
import mh_core as mh

NBODY = 13380  # vertices do grupo 'body' do base.obj do MakeHuman (resto = helpers)


def load_spec(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


class Body:
    """Corpo deformado. Espacos: 'gltf' = metros, Y para cima, frente +Z, pes em y=0."""

    def __init__(self, spec):
        self.spec = spec
        self.base = mh.Base()
        b = spec["body"]
        v, self.ntargets = mh.apply_macros(self.base.verts, {k: b[k] for k in b if k != "details"})
        v = mh.apply_detail_targets(v, b.get("details"))
        self.ymin_dm = v[:NBODY, 1].min()
        self.v_dm = v
        self.bones = mh.bone_positions(self.base, v)
        w = mh.rig_weights()
        per = {}
        for bone, lst in w.items():
            for vi, wt in lst:
                per.setdefault(vi, []).append((bone, wt))
        self.weights = {}  # vi -> [(bone,w)] top4 normalizado
        for vi, lst in per.items():
            lst.sort(key=lambda t: -t[1])
            lst = lst[:4]
            s = sum(t[1] for t in lst)
            self.weights[vi] = [(bn, wt / s) for bn, wt in lst]
        self.dominant = [None] * len(v)
        for vi, lst in self.weights.items():
            self.dominant[vi] = lst[0][0]
        faces = [self.base.faces[i] for i in self.base.body_faces()]
        self.quads = np.array(faces, dtype=np.int64)
        assert self.quads.max() < NBODY, "face de body referencia helper"
        self.face_uv_idx = np.array([self.base.face_uv[i] for i in self.base.body_faces()], dtype=np.int64)
        self.uv = self.base.uvs
        self._normals = None

    # ---- coordenadas
    def g(self, p_dm):
        """dm (MakeHuman, origem no pelvis) -> metros gltf com pes no chao."""
        p = np.array(p_dm, dtype=np.float64)
        p = p.copy()
        p[..., 1] -= self.ymin_dm
        return p * mh.SCALE

    @property
    def verts(self):
        return self.g(self.v_dm[:NBODY])

    def joint(self, name):
        pts = self.base.group_indices(name)
        p = self.v_dm[pts]
        return self.g((p.min(0) + p.max(0)) / 2)

    def bone(self, name):
        h, t, roll, par = self.bones[name]
        return self.g(h), self.g(t), roll, par

    def height(self):
        return float(self.verts[:, 1].max())

    def normals(self):
        if self._normals is None:
            v = self.verts
            n = np.zeros_like(v)
            q = self.quads
            fn = np.cross(v[q[:, 1]] - v[q[:, 0]], v[q[:, 3]] - v[q[:, 0]])
            for k in range(4):
                np.add.at(n, q[:, k], fn)
            l = np.linalg.norm(n, axis=1, keepdims=True)
            self._normals = n / np.maximum(l, 1e-12)
        return self._normals

    def region(self, dom, ymin=None, ymax=None):
        """Mascara de vertices cujo osso dominante esta em 'dom' (set de prefixos)."""
        v = self.verts
        m = np.zeros(NBODY, dtype=bool)
        for i in range(NBODY):
            d = self.dominant[i]
            if d is not None and any(d.startswith(p) for p in dom):
                m[i] = True
        if ymin is not None:
            m &= v[:, 1] >= ymin
        if ymax is not None:
            m &= v[:, 1] <= ymax
        return m


def tris_from_quads(q, fuv=None):
    t = np.concatenate([q[:, [0, 1, 2]], q[:, [0, 2, 3]]], axis=0)
    if fuv is None:
        return t
    tu = np.concatenate([fuv[:, [0, 1, 2]], fuv[:, [0, 2, 3]]], axis=0)
    return t, tu
