"""MakeHuman/MPFB2 data core (numpy only, sem bpy).

Le somente DADOS CC0 do repositorio makehumancommunity/mpfb2 (base.obj, targets,
rig.game_engine.json, weights.game_engine.json, vertex groups). Nenhum codigo
AGPL/GPL e importado: o algoritmo de macro-targets abaixo foi reescrito a partir
do formato dos dados (macro.json) e e codigo proprio do projeto.

Unidade nativa dos dados: decimetro, Y para cima, frente +Z (igual ao glTF).
"""
import gzip
import json
import os
import numpy as np

DATA = os.environ.get("MPFB_DATA", os.path.expanduser("~/art/src/mpfb2/src/mpfb/data"))
SCALE = 0.1  # dm -> m


def _open(path):
    if path.endswith(".gz"):
        return gzip.open(path, "rt")
    return open(path, "r")


class Base:
    def __init__(self):
        verts, uvs, faces, face_uv, groups = [], [], [], [], []
        cur = None
        with open(os.path.join(DATA, "3dobjs", "base.obj")) as f:
            for line in f:
                if line.startswith("v "):
                    verts.append([float(x) for x in line.split()[1:4]])
                elif line.startswith("vt "):
                    uvs.append([float(x) for x in line.split()[1:3]])
                elif line.startswith("g "):
                    cur = line.split()[1]
                elif line.startswith("f "):
                    idx = [p.split("/") for p in line.split()[1:]]
                    faces.append([int(p[0]) - 1 for p in idx])
                    face_uv.append([int(p[1]) - 1 for p in idx])
                    groups.append(cur)
        self.verts = np.array(verts, dtype=np.float64)
        self.uvs = np.array(uvs, dtype=np.float64)
        self.faces, self.face_uv, self.face_group = faces, face_uv, groups
        with open(os.path.join(DATA, "mesh_metadata", "basemesh_vertex_groups.json")) as f:
            self.vgroups = json.load(f)

    def group_indices(self, name):
        out = []
        for a, b in self.vgroups[name]:
            out.extend(range(a, b + 1))
        return np.array(out, dtype=np.int64)

    def body_faces(self):
        return [i for i, g in enumerate(self.face_group) if g == "body"]


_target_cache = {}


def load_target(rel):
    """rel relativo a data/targets, sem extensao. Retorna (idx, delta[n,3])."""
    if rel in _target_cache:
        return _target_cache[rel]
    p = os.path.join(DATA, "targets", rel + ".target.gz")
    if not os.path.exists(p):
        p = os.path.join(DATA, "targets", rel + ".target")
    idx, dl = [], []
    with _open(p) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#") or line[0].isalpha():
                continue
            a = line.split()
            if len(a) < 4:
                continue
            idx.append(int(a[0]))
            dl.append([float(a[1]), float(a[2]), float(a[3])])
    r = (np.array(idx, dtype=np.int64), np.array(dl, dtype=np.float64))
    _target_cache[rel] = r
    return r


def _split(v, lo_name, hi_name, mid=0.5):
    """Peso baixo/alto em torno de 'mid' (muscle, weight, height, proportions)."""
    hi = max(0.0, (v - mid) * 2.0)
    lo = max(0.0, (mid - v) * 2.0)
    return lo, hi


def macro_weights(spec):
    g = float(spec.get("gender", 0.5))      # 0 mulher, 1 homem
    a = float(spec.get("age", 0.5))         # 0.5 = 25 anos, 1 = 90
    m = float(spec.get("muscle", 0.5))
    w = float(spec.get("weight", 0.5))
    h = float(spec.get("height", 0.5))
    p = float(spec.get("proportions", 0.5))
    race = spec.get("race", {"african": 1 / 3, "asian": 1 / 3, "caucasian": 1 / 3})
    gw = {"female": 1 - g, "male": g}
    if a < 0.1875:
        aw = {"baby": 1 - a / 0.1875, "child": a / 0.1875}
    elif a < 0.5:
        t = (a - 0.1875) / (0.5 - 0.1875)
        aw = {"child": 1 - t, "young": t}
    else:
        t = (a - 0.5) / 0.5
        aw = {"young": 1 - t, "old": t}
    mn, mx = _split(m, "min", "max")
    wn, wx = _split(w, "min", "max")
    mw = {"minmuscle": mn, "averagemuscle": 1 - mn - mx, "maxmuscle": mx}
    ww = {"minweight": wn, "averageweight": 1 - wn - wx, "maxweight": wx}
    hn, hx = _split(h, "min", "max")
    hw = {"minheight": hn, "maxheight": hx}
    pn, px = _split(p, "unc", "ideal")
    pw = {"uncommonproportions": pn, "idealproportions": px}
    return gw, aw, mw, ww, hw, pw, race


def apply_macros(base_verts, spec):
    gw, aw, mw, ww, hw, pw, race = macro_weights(spec)
    v = base_verts.copy()
    n = 0

    def add(rel, wt):
        nonlocal n
        if wt < 1e-4:
            return
        idx, dl = load_target(rel)
        if len(idx) == 0:
            return
        v[idx] += dl * wt
        n += 1

    for gk, gv in gw.items():
        for ak, av in aw.items():
            for rk, rv in race.items():
                add(f"macrodetails/{rk}-{gk}-{ak}", gv * av * rv)
            for mk, mv in mw.items():
                for wk, wv in ww.items():
                    c = f"{gk}-{ak}-{mk}-{wk}"
                    add(f"macrodetails/universal-{c}", gv * av * mv * wv)
                    for hk, hv in hw.items():
                        add(f"macrodetails/height/{c}-{hk}", gv * av * mv * wv * hv)
                    for pk, pv in pw.items():
                        add(f"macrodetails/proportions/{c}-{pk}", gv * av * mv * wv * pv)
    return v, n


def apply_detail_targets(v, details):
    """details: {"torso/torso-vshape-incr": 0.6, ...} (peso 0..1)."""
    for rel, wt in (details or {}).items():
        idx, dl = load_target(rel)
        v[idx] += dl * float(wt)
    return v


def rig_def():
    with open(os.path.join(DATA, "rigs", "standard", "rig.game_engine.json")) as f:
        return json.load(f)


def rig_weights():
    with open(os.path.join(DATA, "rigs", "standard", "weights.game_engine.json")) as f:
        return json.load(f)["weights"]


def joint_position(base, verts, spec):
    st = spec["strategy"]
    if st == "CUBE":
        idx = base.group_indices(spec["cube_name"])
        pts = verts[idx]
        return (pts.min(0) + pts.max(0)) / 2.0 if len(pts) else np.array(spec["default_position"])
    if st == "MEAN":
        return verts[spec["vertex_indices"]].mean(0)
    if st == "VERTEX":
        return verts[spec["vertex_index"]]
    return np.array(spec["default_position"])


def bone_positions(base, verts):
    """Retorna {bone: (head, tail, roll, parent)} em dm (Y-up)."""
    rd = rig_def()
    out = {}
    for name, b in rd.items():
        out[name] = (joint_position(base, verts, b["head"]),
                     joint_position(base, verts, b["tail"]),
                     b.get("roll", 0.0), b.get("parent", ""))
    return out
