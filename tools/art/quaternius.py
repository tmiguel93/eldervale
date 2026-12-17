"""Leitor de pecas glTF do pacote Quaternius 'Modular Character Outfits - Fantasy' (CC0) + utilitarios (numpy, sem bpy).

- Le malha/skin de um .gltf (+ .bin) sem Blender; esqueleto de 65 juntas (nomes estilo UE).
- Mapeia nomes Quaternius -> nomes do esqueleto 'game_engine' do pipeline (53 juntas): Head->head, root->Root,
  juntas *_leaf descartadas (pesos movidos para o pai).
- Simplificacao com meshoptimizer (python 'meshoptimizer') preservando bordas/UV.
"""
import json
import os
import numpy as np

_CT = {5120: "i1", 5121: "u1", 5122: "i2", 5123: "u2", 5125: "u4", 5126: "f4"}
_NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def _acc(g, bins, i):
    a = g["accessors"][i]
    bv = g["bufferViews"][a["bufferView"]]
    n = _NC[a["type"]]
    dt = np.dtype(_CT[a["componentType"]])
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    cnt = a["count"]
    item = dt.itemsize * n
    st = bv.get("byteStride", item)
    raw = np.frombuffer(bins[bv["buffer"]], dtype=np.uint8, count=st * (cnt - 1) + item, offset=off)
    arr = np.lib.stride_tricks.as_strided(raw, shape=(cnt, item), strides=(st, 1)).copy().view(dt).reshape(cnt, n)
    if a.get("normalized"):
        arr = arr.astype(np.float32) / np.iinfo(dt).max
    return arr


def _quat_mat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def _local(n):
    if "matrix" in n:
        return np.array(n["matrix"]).reshape(4, 4).T
    M = np.eye(4)
    M[:3, :3] = _quat_mat(n.get("rotation", [0, 0, 0, 1])) * np.array(n.get("scale", [1, 1, 1]))
    M[:3, 3] = n.get("translation", [0, 0, 0])
    return M


def map_name(n):
    if n == "Head":
        return "head"
    if n == "root":
        return "Root"
    return n


def is_leaf(n):
    return "_leaf" in n


def load_part(path):
    """Retorna dict: name, V (N,3) float32 (m, gltf), N, UV, J (N,4 nomes Q), Wt (N,4), F (M,3), skel."""
    g = json.load(open(path, encoding="utf-8"))
    d = os.path.dirname(path)
    bins = [open(os.path.join(d, b["uri"]), "rb").read() for b in g["buffers"]]
    nodes = g["nodes"]
    par = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            par[c] = i
    wcache = {}

    def world(i):
        if i not in wcache:
            M = _local(nodes[i])
            wcache[i] = world(par[i]) @ M if i in par else M
        return wcache[i]
    skin = g["skins"][0]
    jn = [nodes[j]["name"] for j in skin["joints"]]
    skel = {}
    for j in skin["joints"]:
        nm = nodes[j]["name"]
        p = nodes[par[j]]["name"] if j in par else None
        skel[nm] = dict(pos=world(j)[:3, 3].astype(np.float64), parent=p if p in jn else None)
    mn = next(n for n in nodes if "mesh" in n)
    Mw = world(nodes.index(mn))
    assert np.allclose(Mw, np.eye(4), atol=1e-4), f"{path}: no da malha com transformacao {Mw}"
    pr = g["meshes"][mn["mesh"]]["primitives"][0]
    at = pr["attributes"]
    V = _acc(g, bins, at["POSITION"]).astype(np.float32)
    Nn = _acc(g, bins, at["NORMAL"]).astype(np.float32)
    UV = _acc(g, bins, at["TEXCOORD_0"]).astype(np.float32)
    J = _acc(g, bins, at["JOINTS_0"]).astype(np.int64)
    Wt = _acc(g, bins, at["WEIGHTS_0"]).astype(np.float32)
    F = _acc(g, bins, pr["indices"]).astype(np.int64).reshape(-1, 3)
    names = np.array(jn)
    return dict(name=os.path.splitext(os.path.basename(path))[0], V=V, Nn=Nn, UV=UV, J=names[J], Wt=Wt, F=F, skel=skel,
                joint_order=jn)


def vertex_bone_lists(part):
    """Por vertice [(osso_alvo, peso)] com nomes do esqueleto de 53 ossos; pesos de *_leaf vao para o pai."""
    skel = part["skel"]
    out = []
    for i in range(len(part["V"])):
        acc = {}
        for jname, w in zip(part["J"][i], part["Wt"][i]):
            if w <= 1e-6:
                continue
            nm = str(jname)
            while is_leaf(nm):
                nm = skel[nm]["parent"]
            nm = map_name(nm)
            acc[nm] = acc.get(nm, 0.0) + float(w)
        s = sum(acc.values())
        lst = sorted(acc.items(), key=lambda t: -t[1])[:4]
        s = sum(w for _, w in lst)
        out.append([(b, w / s) for b, w in lst])
    return out


def dominant(wl):
    return [l[0][0] if l else None for l in wl]


def compact(V, Nn, UV, F, wl, keep_faces):
    """Mantem so as faces 'keep_faces' (bool) e remove vertices nao usados."""
    F = F[keep_faces]
    used = np.unique(F)
    remap = -np.ones(len(V), dtype=np.int64)
    remap[used] = np.arange(len(used))
    return V[used], Nn[used], UV[used], remap[F], [wl[i] for i in used]


def weld(V, Nn, UV, F, wl, use_normal=False):
    """Une vertices com mesma posicao+UV (+normal opcional); util quando a malha tem camadas coincidentes."""
    key = {}
    rep, remap = [], np.zeros(len(V), dtype=np.int64)
    for i in range(len(V)):
        k = (tuple(np.round(V[i], 5)), tuple(np.round(UV[i], 5))) + ((tuple(np.round(Nn[i], 2)),) if use_normal else ())
        j = key.setdefault(k, len(rep))
        if j == len(rep):
            rep.append(i)
        remap[i] = j
    rep = np.array(rep)
    return V[rep], Nn[rep], UV[rep], remap[F], [wl[i] for i in rep]


def simplify(V, Nn, UV, F, wl, ratio, lock_border=True, error=0.02, weld_uv=False, sloppy=False):
    """meshoptimizer: reduz para ~ratio dos triangulos, metrica com UV+normal; retorna malha compacta."""
    import ctypes
    import meshoptimizer as mo
    from meshoptimizer.simplifier import lib as _lib
    _P = ctypes.POINTER
    _lib.meshopt_simplifyWithAttributes.restype = ctypes.c_size_t
    _lib.meshopt_simplifyWithAttributes.argtypes = [
        _P(ctypes.c_uint), _P(ctypes.c_uint), ctypes.c_size_t, _P(ctypes.c_float), ctypes.c_size_t, ctypes.c_size_t,
        _P(ctypes.c_float), ctypes.c_size_t, _P(ctypes.c_float), ctypes.c_size_t, _P(ctypes.c_ubyte), ctypes.c_size_t,
        ctypes.c_float, ctypes.c_uint, _P(ctypes.c_float)]
    if ratio >= 0.999:
        return V, Nn, UV, F, wl
    if weld_uv:
        V, Nn, UV, F, wl = weld(V, Nn, UV, F, wl)
    if sloppy:
        import ctypes as c
        from meshoptimizer.simplifier import lib as L
        L.meshopt_simplifySloppy.restype = c.c_size_t
        L.meshopt_simplifySloppy.argtypes = [c.POINTER(c.c_uint), c.POINTER(c.c_uint), c.c_size_t, c.POINTER(c.c_float),
                                             c.c_size_t, c.c_size_t, c.c_size_t, c.c_float, c.POINTER(c.c_float)]
        idx = np.ascontiguousarray(F.reshape(-1).astype(np.uint32))
        pos = np.ascontiguousarray(V.astype(np.float32))
        dst = np.zeros_like(idx)
        n = L.meshopt_simplifySloppy(dst.ctypes.data_as(c.POINTER(c.c_uint)), idx.ctypes.data_as(c.POINTER(c.c_uint)),
                                     len(idx), pos.ctypes.data_as(c.POINTER(c.c_float)), len(pos), 12,
                                     int(len(idx) * ratio) // 3 * 3, error, None)
        F2 = dst[:n].reshape(-1, 3).astype(np.int64)
        V, Nn = V, vertex_normals_np(V, F2)
        return compact(V, Nn, UV, F2, wl, np.ones(len(F2), bool))
    idx = np.ascontiguousarray(F.reshape(-1).astype(np.uint32))
    pos = np.ascontiguousarray(V.astype(np.float32))
    attr = np.ascontiguousarray(np.concatenate([UV, Nn], axis=1).astype(np.float32))
    aw = np.array([1.5, 1.5, 0.4, 0.4, 0.4], dtype=np.float32)
    dst = np.zeros_like(idx)
    opts = mo.SIMPLIFY_LOCK_BORDER if lock_border else 0
    n = mo.simplify_with_attributes(dst, idx, pos, attr, aw, target_index_count=int(len(idx) * ratio) // 3 * 3,
                                    target_error=error, options=opts)
    F2 = dst[:n].reshape(-1, 3).astype(np.int64)
    keep = np.ones(len(F2), bool)
    return compact(V, Nn, UV, F2, wl, keep)


def vertex_normals_np(V, F):
    fn = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    keys = {}
    pid = np.array([keys.setdefault(tuple(np.round(v, 5)), len(keys)) for v in V])
    acc = np.zeros((len(keys), 3))
    for k in range(3):
        np.add.at(acc, pid[F[:, k]], fn)
    acc /= np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-12)
    return acc[pid].astype(np.float32)
