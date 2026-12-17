"""Partes de malha (corpo, olhos, roupas, cabelo) independentes de bpy."""
import numpy as np
import texgen as tg
from common import NBODY, tris_from_quads


class Part:
    def __init__(self, name, V, F, UVL, W, mat):
        self.name = name
        self.V = np.asarray(V, dtype=np.float64)       # (N,3) gltf
        self.F = [list(map(int, f)) for f in F]        # polys (3 ou 4)
        self.UVL = np.asarray(UVL, dtype=np.float64)   # (nloops,2)
        self.W = W                                     # lista por vertice [(bone,w)]
        self.mat = mat                                 # nome do material

    def tri_arrays(self):
        pos, uv = [], []
        k = 0
        for f in self.F:
            n = len(f)
            loops = list(range(k, k + n))
            for i in range(1, n - 1):
                tri = [0, i, i + 1]
                pos.append([self.V[f[j]] for j in tri])
                uv.append([self.UVL[loops[j]] for j in tri])
            k += n
        return np.array(uv), np.array(pos)


def body_part(body):
    q = body.quads
    fu = body.face_uv_idx
    UVL = body.uv[fu.reshape(-1)]
    W = [body.weights.get(i, [("pelvis", 1.0)]) for i in range(NBODY)]
    return Part("Body", body.verts, q.tolist(), UVL, W, "skin")


def uv_sphere(center, radius, front=(0, 0, 1), nu=24, nv=16):
    """Esfera para olho; UV = projecao planar frontal (iris no centro)."""
    V, F = [], []
    for j in range(nv + 1):
        th = np.pi * j / nv
        for i in range(nu):
            ph = 2 * np.pi * i / nu
            V.append([np.sin(th) * np.cos(ph), np.cos(th), np.sin(th) * np.sin(ph)])
    V = np.array(V)
    # rotaciona: polo +Z (frente) -> usamos eixo Z como polo
    V = V[:, [0, 2, 1]]
    V[:, 1] *= -1
    for j in range(nv):
        for i in range(nu):
            a = j * nu + i
            b = j * nu + (i + 1) % nu
            F.append([a, b, b + nu, a + nu])
    UVs = 0.5 + 0.5 * V[:, :2] * np.array([1, 1])
    UVL = np.array([UVs[v] for f in F for v in f])
    P = np.array(center) + V * radius
    return P, F, UVL
