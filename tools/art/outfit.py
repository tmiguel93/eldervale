"""Monta partes (corpo, olhos, roupas, armadura, cabelo) e materiais a partir da especificacao JSON.

Roupas = 'cascas' (shells): faces do corpo MakeHuman selecionadas por osso dominante + plano de corte,
deslocadas ao longo da normal. Herdam UV e pesos de pele do corpo => deformam com o esqueleto sem retarget.
Acessorios (domos, capa, aljava, cabelo comprido) sao malhas procedurais com pesos proprios.
"""
import numpy as np
from scipy.spatial import cKDTree
import parts as pt
import materials as mt
import texgen as tg
from common import NBODY

TORSO = ("spine_", "clavicle_")
ARMS = ("upperarm_", "lowerarm_")
HANDS = ("hand_", "index_", "middle_", "ring_", "pinky_", "thumb_")
LEGS = ("thigh_", "calf_")
FEET = ("foot_", "ball_")


class Ctx:
    def __init__(self, body, spec):
        self.body, self.spec = body, spec
        self.V = body.verts
        self.N = body.normals()
        self.H = body.height()
        self.pelvis_y = body.bone("pelvis")[0][1]
        self.neck_y = body.bone("neck_01")[0][1]
        self.head_y = body.bone("head")[0][1]
        self.knee_y = body.bone("calf_l")[0][1]
        self.ankle_y = body.bone("foot_l")[0][1]
        self.shoulder_y = body.bone("upperarm_l")[0][1]
        self.elbow_y = body.bone("lowerarm_l")[0][1]
        self.le, self.re = body.joint("joint-l-eye"), body.joint("joint-r-eye")
        self.ec = (self.le + self.re) / 2
        self.tree = cKDTree(self.V)
        self.matdefs = {}
        self.parts = []
        self.atlas_cells = {}


def shell(cx, name, mask, offset, mat, extra_off=None, wfix=None, uv=None, disp=None):
    """Casca a partir das faces do corpo cujos 4 vertices estao em 'mask'."""
    q = cx.body.quads
    keep = mask[q].all(axis=1)
    qf = q[keep]
    used = np.unique(qf)
    remap = -np.ones(NBODY, dtype=np.int64)
    remap[used] = np.arange(len(used))
    off = np.full(NBODY, float(offset)) if np.isscalar(offset) else np.asarray(offset, dtype=np.float64)
    if extra_off is not None:
        off = off + extra_off
    V = cx.V[used] + cx.N[used] * off[used][:, None]
    if disp is not None:
        V = V + disp[used]
    F = remap[qf].tolist()
    fuv = cx.body.face_uv_idx[keep]
    UVL = cx.body.uv[fuv.reshape(-1)]
    W = [cx.body.weights.get(int(i), [("pelvis", 1.0)]) for i in used]
    if wfix is not None:
        W = [wfix(int(i), w) for i, w in zip(used, W)]
    p = pt.Part(name, V, F, UVL, W, mat)
    p.src_idx = used
    return p


def planar_uv(V, axes=(0, 1), cell=(0, 0), n=4):
    a = V[:, list(axes)]
    mn, mx = a.min(0), a.max(0)
    t = (a - mn) / np.maximum(mx - mn, 1e-6)
    return (t * 0.92 + 0.04 + np.array(cell)) / n


def custom_part(cx, name, V, F, W, mat, cell, n=4, axes=(0, 1)):
    V = np.asarray(V)
    uvv = planar_uv(V, axes, cell, n)
    UVL = np.array([uvv[i] for f in F for i in f])
    return pt.Part(name, V, F, UVL, W, mat)


def dome(center, radius, scale=(1, 1, 1), ntheta=14, nphi=20, z0=0.0, hemi=True):
    V, F = [], []
    th_max = np.pi / 2 if hemi else np.pi
    for j in range(ntheta + 1):
        th = th_max * j / ntheta
        for i in range(nphi):
            ph = 2 * np.pi * i / nphi
            V.append([np.sin(th) * np.cos(ph), np.cos(th), np.sin(th) * np.sin(ph)])
    V = np.array(V) * radius * np.array(scale) + center
    for j in range(ntheta):
        for i in range(nphi):
            a = j * nphi + i
            b = j * nphi + (i + 1) % nphi
            F.append([a, b, b + nphi, a + nphi])
    return V, F


def grid(U, Vv, fn):
    """Malha parametrica: fn(u,v)->xyz com u,v arrays (nu,nv)."""
    uu, vv = np.meshgrid(U, Vv, indexing="ij")
    P = fn(uu, vv).reshape(-1, 3)
    nu, nv = len(U), len(Vv)
    F = []
    for i in range(nu - 1):
        for j in range(nv - 1):
            a = i * nv + j
            F.append([a, a + nv, a + nv + 1, a + 1])
    return P, F


def weights_by_nearest(cx, P, k=3, scale_leg=None):
    d, idx = cx.tree.query(P, k=k)
    W = []
    for row_d, row_i in zip(d, idx):
        acc = {}
        wsum = 0
        for dd, ii in zip(np.atleast_1d(row_d), np.atleast_1d(row_i)):
            w = 1.0 / (dd + 0.01)
            for bn, bw in cx.body.weights.get(int(ii), [("pelvis", 1.0)]):
                acc[bn] = acc.get(bn, 0) + w * bw
            wsum += w
        lst = sorted(acc.items(), key=lambda t: -t[1])[:4]
        s = sum(t[1] for t in lst)
        W.append([(b, w / s) for b, w in lst])
    return W


def tint(c, k):
    return [min(1, x * k) for x in c]


# ---------------------------------------------------------------- pecas
def add_mat(cx, name, shader, size=512, rough=0.8, metal=0.0, mr=None, double=True):
    cx.matdefs[name] = dict(shader=shader, size=size, rough=rough, metal=metal, mr=mr, double=double)


def p_tunic(cx, o):
    b = cx.body
    long_sleeve = o.get("sleeves", "short")
    dom = TORSO + ("upperarm_",) + (("lowerarm_",) if long_sleeve == "long" else ()) + ("pelvis", "thigh_", "neck_")
    m = b.region(dom, ymin=o.get("hem", 0.44) * cx.H, ymax=cx.neck_y + 0.012)
    m &= ~np.array([d is not None and (d.startswith("thigh_") and cx.V[i, 1] < o.get("hem", 0.44) * cx.H + 0.0) for i, d in enumerate(b.dominant[:NBODY])])
    col = o.get("color", [0.35, 0.28, 0.22])
    add_mat(cx, "tunic", mt.cloth_shader(col, tint(col, 0.6), dirt=o.get("dirt", 0.3), seed=11), rough=0.92)
    cx.parts.append(shell(cx, "Tunic", m, o.get("offset", 0.014), "tunic"))


def p_trousers(cx, o):
    b = cx.body
    m = b.region(("pelvis", "thigh_", "calf_"), ymax=cx.pelvis_y + 0.035)
    if o.get("shorts"):
        m &= cx.V[:, 1] > cx.knee_y + 0.08
    col = o.get("color", [0.25, 0.20, 0.16])
    add_mat(cx, "trousers", mt.cloth_shader(col, tint(col, 0.65), dirt=o.get("dirt", 0.4), seed=12), rough=0.95)
    cx.parts.append(shell(cx, "Trousers", m, 0.006, "trousers"))


def p_boots(cx, o):
    b = cx.body
    top = cx.knee_y - 0.02 if o.get("tall") else cx.ankle_y + 0.16
    m = b.region(FEET + ("calf_",), ymax=top)
    col = o.get("color", [0.18, 0.12, 0.08])
    add_mat(cx, "leather", mt.leather_shader(col, seed=13), rough=0.7)
    cx.parts.append(shell(cx, "Boots", m, 0.011, "leather"))


def p_gloves(cx, o):
    b = cx.body
    m = b.region(HANDS)
    add_mat(cx, "leather", mt.leather_shader(o.get("color", [0.20, 0.13, 0.08]), seed=13), rough=0.7)
    cx.parts.append(shell(cx, "Gloves", m, 0.0035, "leather"))


def p_bracers(cx, o):
    b = cx.body
    t = cx.elbow_y
    wr = b.bone("hand_l")[0][1]
    m = b.region(("lowerarm_",), ymax=t - 0.02)
    m &= cx.V[:, 1] < t - 0.03
    add_mat(cx, "leather", mt.leather_shader(o.get("color", [0.22, 0.14, 0.09]), seed=13), rough=0.7)
    cx.parts.append(shell(cx, "Bracers", m, 0.010, "leather"))


def p_belt(cx, o):
    b = cx.body
    y0 = cx.pelvis_y + 0.012
    m = b.region(("pelvis", "spine_01", "thigh_"), ymin=y0 - 0.022, ymax=y0 + 0.030)
    add_mat(cx, "leather", mt.leather_shader(o.get("color", [0.16, 0.10, 0.06]), seed=13), rough=0.6)
    cx.parts.append(shell(cx, "Belt", m, 0.016, "leather"))


def p_cuirass(cx, o):
    b = cx.body
    m = b.region(("spine_", "pelvis"), ymin=cx.pelvis_y + 0.03, ymax=cx.shoulder_y - 0.05)
    m &= ~np.array([d is not None and d.startswith("clavicle") for d in b.dominant[:NBODY]])
    col = o.get("color", [0.55, 0.55, 0.58])
    add_mat(cx, "metal", mt.metal_shader(col, rust=o.get("rust", 0.25), seed=21), size=512, rough=0.45, metal=1.0,
            mr=mt.metal_mr_shader(0.45, 1.0, o.get("rust", 0.25), 21))
    cx.parts.append(shell(cx, "Cuirass", m, 0.018, "metal"))


def p_fur_mantle(cx, o):
    b = cx.body
    m = b.region(("clavicle_", "spine_03", "neck_", "upperarm_"), ymin=cx.shoulder_y - 0.08, ymax=cx.neck_y + 0.01)
    rng = np.random.default_rng(7)
    noise = tg.fbm(cx.V * 40, 2, 3) * 0.02
    col = o.get("color", [0.28, 0.2, 0.14])
    def fur(P):
        s = tg.vnoise(np.stack([P[:, 0] * 420, P[:, 1] * 60, P[:, 2] * 420], 1), 8)
        n = tg.fbm(P * 9, 3, 2)
        c = np.array(col)[None] * (0.45 + 1.1 * s)[:, None] * (0.7 + 0.6 * n)[:, None]
        return np.clip(c, 0, 1)
    add_mat(cx, "fur", fur, rough=1.0)
    cx.parts.append(shell(cx, "FurMantle", m, 0.030, "fur", extra_off=noise))


def p_pauldrons(cx, o):
    col = o.get("color", [0.55, 0.55, 0.58])
    add_mat(cx, "metal_acc", mt.metal_shader(col, rust=o.get("rust", 0.25), seed=22), size=512, rough=0.45, metal=1.0,
            mr=mt.metal_mr_shader(0.45, 1.0, o.get("rust", 0.25), 22))
    for k, side in enumerate(("l", "r")):
        h, t, _, _ = cx.body.bone(f"upperarm_{side}")
        c = h + np.array([0.01 * np.sign(h[0]), 0.015, 0.0])
        V, F = dome(c, 0.092, (1.0, 0.75, 1.05), 10, 18)
        V[:, 0] = c[0] + (V[:, 0] - c[0]) * 1.0
        # inclina para fora ao longo do braco
        W = [[(f"upperarm_{side}", 0.65), (f"clavicle_{side}", 0.35)] for _ in range(len(V))]
        cx.parts.append(custom_part(cx, f"Pauldron_{side.upper()}", V, F, W, "metal_acc", (k, 0)))


def p_helmet(cx, o):
    col = o.get("color", [0.5, 0.5, 0.53])
    add_mat(cx, "metal_acc", mt.metal_shader(col, rust=o.get("rust", 0.3), seed=23), size=512, rough=0.5, metal=1.0,
            mr=mt.metal_mr_shader(0.5, 1.0, o.get("rust", 0.3), 23))
    ec = cx.ec
    c = np.array([0, ec[1] + 0.02, ec[2] - 0.065])
    V, F = dome(c, 0.103, (1.0, 1.0, 1.12), 10, 22)
    # corta para tras da testa: remove calota baixa -> mantemos domo; aba (anel) na linha da testa
    # anel
    ring_V, ring_F = [], []
    nph = 22
    for yy, rr in ((ec[1] + 0.036, 0.109), (ec[1] + 0.026, 0.109)):
        for i in range(nph):
            ph = 2 * np.pi * i / nph
            ring_V.append([c[0] + rr * np.cos(ph), yy, c[2] + rr * 1.12 * np.sin(ph)])
    ring_F = [[i, (i + 1) % nph, nph + (i + 1) % nph, nph + i] for i in range(nph)]
    # protecao nasal (placa fina)
    nx = 0.011
    nose = [[-nx, ec[1] + 0.034, ec[2] + 0.06], [nx, ec[1] + 0.034, ec[2] + 0.06],
            [nx, ec[1] - 0.03, ec[2] + 0.068], [-nx, ec[1] - 0.03, ec[2] + 0.068]]
    allV = np.vstack([V, np.array(ring_V), np.array(nose)])
    allF = [f for f in F] + [[a + len(V) for a in f] for f in ring_F] + [[len(V) + 2 * nph + k for k in (0, 1, 2, 3)]]
    W = [[("head", 1.0)]] * len(allV)
    cx.parts.append(custom_part(cx, "Helmet", allV, allF, W, "metal_acc", (2, 0), axes=(0, 2)))


def p_hair(cx, o):
    ec = cx.ec
    b = cx.body
    col = o.get("color", cx.spec.get("hair", {}).get("color", [0.10, 0.07, 0.05]))
    add_mat(cx, "hair", mt.hair_shader(col, gray=o.get("gray", 0.0)), size=256, rough=0.55)
    m = b.region(("head", "neck_"), ymin=ec[1] + 0.045)
    back = b.region(("head", "neck_"), ymin=ec[1] - 0.05) & (cx.V[:, 2] < ec[2] - 0.065)
    m = m | back
    m &= cx.V[:, 1] > cx.neck_y + 0.02
    # esfera de UV p/ cabelo
    p = shell(cx, "Hair", m, 0.011, "hair", extra_off=tg.fbm(cx.V * 55, 2, 5) * 0.008)
    # UV esferico em torno do centro da cabeca (fluxo vertical)
    c = np.array([0, ec[1], ec[2] - 0.06])
    d = p.V - c
    u = np.arctan2(d[:, 0], d[:, 2]) / (2 * np.pi) + 0.5
    v = (p.V[:, 1] - c[1]) / 0.22 + 0.2
    uvv = np.stack([u, v], 1)
    p.UVL = np.array([uvv[i] for f in p.F for i in f])
    cx.parts.append(p)
    style = o.get("style", "short")
    if style in ("long", "braids"):
        n_th, n_v = 28, 9
        length = o.get("length", 0.34)
        top_y = ec[1] + 0.045
        rng = np.random.default_rng(o.get("seed", 3))
        lens = length * (0.85 + 0.3 * rng.random(n_th))
        def fn(u, v):
            th = np.pi * (0.5 + 1.0 * u)        # cobre as costas/lados (0..1 => 90..270 graus)
            r = 0.108 + 0.02 * v + 0.04 * v * v
            y = top_y - v * 0.1 - v * lens[(u * (n_th - 1)).astype(int).clip(0, n_th - 1)] * 0 
            L = lens[np.round(u * (n_th - 1)).astype(int).clip(0, n_th - 1)]
            y = top_y - 0.02 - v * L
            sh = np.clip((top_y - y - 0.12) / 0.2, 0, 1)
            x = r * np.sin(th) * (1 + 0.5 * sh)
            z = ec[2] - 0.06 + r * np.cos(th) * 1.05 - 0.02 * sh
            return np.stack([x, y, z], -1)
        P, F = grid(np.linspace(0, 1, n_th), np.linspace(0, 1, n_v), fn)
        W = []
        for q in P:
            s = float(np.clip((ec[1] + 0.03 - q[1]) / 0.25, 0, 1))
            W.append([("head", 1 - 0.8 * s), ("spine_03", 0.8 * s)] if s > 0.02 else [("head", 1.0)])
        hp = custom_part(cx, "HairLong", P, F, W, "hair", (0, 0), n=1, axes=(0, 1))
        cx.parts.append(hp)


def p_beard(cx, o):
    ec = cx.ec
    b = cx.body
    col = o.get("color", cx.spec.get("hair", {}).get("color", [0.10, 0.07, 0.05]))
    add_mat(cx, "hair", mt.hair_shader(col, gray=o.get("gray", 0.0)), size=256, rough=0.55)
    m = b.region(("head",), ymax=ec[1] - 0.045, ymin=ec[1] - 0.15)
    m &= cx.V[:, 2] > ec[2] - 0.075
    m &= np.abs(cx.V[:, 0]) < 0.085
    # exclui area da boca (mantem labio visivel)
    mouth_y = ec[1] - 0.072
    keep = ~((np.abs(cx.V[:, 1] - mouth_y) < 0.010) & (np.abs(cx.V[:, 0]) < 0.026))
    m &= keep
    p = shell(cx, "Beard", m, 0.009, "hair", extra_off=tg.fbm(cx.V * 80, 2, 6) * 0.007)
    c = np.array([0, ec[1], ec[2] - 0.06])
    d = p.V - c
    uvv = np.stack([np.arctan2(d[:, 0], d[:, 2]) / (2 * np.pi) + 0.5, (p.V[:, 1] - c[1]) / 0.22 + 0.2], 1)
    p.UVL = np.array([uvv[i] for f in p.F for i in f])
    cx.parts.append(p)
    L = o.get("length", 0.0)
    if L > 0:
        chin_y = ec[1] - 0.125
        def fn(u, v):
            x = (u - 0.5) * 0.12 * (1 - 0.85 * v)
            y = chin_y + 0.02 - v * L
            z = ec[2] + 0.052 - 0.01 * v + 0.012 * np.cos((u - 0.5) * np.pi)
            return np.stack([x, y, z], -1)
        P, F = grid(np.linspace(0, 1, 8), np.linspace(0, 1, 6), fn)
        W = []
        for q in P:
            s = float(np.clip((chin_y - q[1]) / (L + 1e-6), 0, 1))
            W.append([("head", 1 - 0.6 * s), ("neck_01", 0.6 * s)] if s > 0.01 else [("head", 1.0)])
        cx.parts.append(custom_part(cx, "BeardLong", P, F, W, "hair", (0, 0), n=1, axes=(0, 1)))


def p_hood(cx, o):
    ec = cx.ec
    b = cx.body
    col = o.get("color", [0.2, 0.22, 0.3])
    add_mat(cx, "hood", mt.cloth_shader(col, tint(col, 0.55), dirt=0.25, seed=31), rough=0.95)
    m = b.region(("head", "neck_"), ymin=cx.neck_y + 0.005)
    face = (cx.V[:, 2] > ec[2] - 0.02) & (cx.V[:, 1] < ec[1] + 0.07) & (np.abs(cx.V[:, 0]) < 0.095)
    m &= ~face
    cx.parts.append(shell(cx, "Hood", m, 0.026, "hood", extra_off=tg.fbm(cx.V * 15, 2, 4) * 0.012))


def p_robe(cx, o):
    b = cx.body
    col = o.get("color", [0.18, 0.2, 0.34])
    trim = o.get("trim", [0.78, 0.62, 0.25])
    add_mat(cx, "robe", mt.cloth_shader(col, tint(col, 0.55), dirt=0.2, seed=41), rough=0.92)
    add_mat(cx, "robe_skirt", mt.cloth_shader(col, tint(col, 0.55), dirt=0.2, seed=42, stripe=(0.0, 0.06, trim)), rough=0.92)
    top = cx.neck_y + 0.012
    excl = HANDS + ("head", "ball_", "foot_", "thigh_", "calf_")
    m = np.array([d is not None and not d.startswith(excl) for d in b.dominant[:NBODY]])
    m &= (cx.V[:, 1] > cx.pelvis_y - 0.06) & (cx.V[:, 1] < top)
    arm = np.array([d is not None and d.startswith("lowerarm_") for d in b.dominant[:NBODY]])
    uparm = np.array([d is not None and d.startswith("upperarm_") for d in b.dominant[:NBODY]])
    off = 0.024 + 0.022 * uparm + 0.04 * arm
    cx.parts.append(shell(cx, "Robe", m, off, "robe"))
    # saia conica (anel -> barra)
    y_top = cx.pelvis_y + 0.02
    wt = np.array([d is not None and d.startswith(("spine_", "pelvis")) for d in b.dominant[:NBODY]]) & (np.abs(cx.V[:, 1] - y_top) < 0.03)
    ax_t = np.abs(cx.V[wt, 0]).max() + 0.035
    zt0, zt1 = cx.V[wt, 2].min() - 0.035, cx.V[wt, 2].max() + 0.035
    sel = (cx.V[:, 1] > y_top - 0.30) & (cx.V[:, 1] < y_top + 0.02) & (cx.V[:, 2] > -0.3)
    sel &= np.array([d is not None and d.startswith(("thigh_", "pelvis", "spine_", "calf_")) for d in b.dominant[:NBODY]])
    ax0 = np.abs(cx.V[sel, 0]).max() + 0.07
    zmin, zmax = cx.V[sel, 2].min() - 0.07, cx.V[sel, 2].max() + 0.07
    zc, az0 = (zmin + zmax) / 2, (zmax - zmin) / 2
    hem = 0.035
    nr, nrow = 32, 10
    P, F, UVL = [], [], []
    for j in range(nrow):
        sj = j / (nrow - 1)
        y = y_top - sj * (y_top - hem)
        for i in range(nr):
            ph = 2 * np.pi * i / nr
            wave = 0.012 * np.sin(ph * 6 + 1.3) * sj
            k4 = min(sj * 4.0, 1.0)
            ax = ax_t + (ax0 - ax_t) * k4 + 0.22 * sj + wave
            az = (zt1 - zt0) / 2 + (az0 - (zt1 - zt0) / 2) * k4 + 0.20 * sj + wave
            P.append([ax * np.sin(ph), y + 0.5 * wave, (zt0 + zt1) / 2 * (1 - k4) + zc * k4 + az * np.cos(ph)])
    P = np.array(P)
    for j in range(nrow - 1):
        for i in range(nr):
            a0 = j * nr + i
            a1 = j * nr + (i + 1) % nr
            F.append([a0, a1, a1 + nr, a0 + nr])
            for v in (a0, a1, a1 + nr, a0 + nr):
                UVL.append([(v % nr) / nr, 1 - (v // nr) / (nrow - 1)])
    W = []
    for q in P:
        sj = (y_top - q[1]) / (y_top - hem)
        side = "l" if q[0] >= 0 else "r"
        k = 0.08 + 0.18 * min(sj * 1.5, 1.0)
        lowbone = f"thigh_{side}" if sj < 0.5 else f"calf_{side}"
        if sj < 0.02:
            W.append([("pelvis", 1.0)])
        else:
            W.append([("pelvis", 1 - k), (lowbone, k)])
    cx.parts.append(pt.Part("RobeSkirt", P, F, UVL, W, "robe_skirt"))


def p_cape(cx, o):
    col = o.get("color", [0.25, 0.3, 0.2])
    add_mat(cx, "cape", mt.cloth_shader(col, tint(col, 0.5), dirt=0.35, seed=51), rough=0.95)
    V = cx.V
    L = o.get("length", 0.95)
    top = cx.shoulder_y + 0.01
    nu, nv = 14, 12
    back = {}
    def zback(x, y):
        sel = (np.abs(V[:, 0] - x) < 0.05) & (np.abs(V[:, 1] - y) < 0.03) & (V[:, 2] < 0.05)
        return V[sel, 2].min() if sel.any() else -0.10
    ys = top - np.linspace(0, 1, nv) * L
    P = []
    for j, y in enumerate(ys):
        v = j / (nv - 1)
        w = 0.20 + 0.14 * v
        for i in range(nu):
            u = (i / (nu - 1)) * 2 - 1
            x = u * w
            zb = zback(x * 0.6, y)
            z = zb - 0.022 - 0.12 * v ** 1.6 - 0.02 * (1 - abs(u))
            P.append([x, y, z])
    P = np.array(P)
    F = [[j * nu + i, j * nu + i + 1, (j + 1) * nu + i + 1, (j + 1) * nu + i] for j in range(nv - 1) for i in range(nu - 1)]
    W = []
    for q in P:
        v = (top - q[1]) / L
        if v < 0.15:
            W.append([("spine_03", 0.7), ("clavicle_l" if q[0] > 0 else "clavicle_r", 0.3)])
        elif v < 0.55:
            W.append([("spine_03", 0.5), ("spine_01", 0.5)])
        else:
            W.append([("spine_01", 0.5), ("pelvis", 0.5)])
    UVL = []
    for f in F:
        for i in f:
            UVL.append([(i % nu) / (nu - 1), 1 - (i // nu) / (nv - 1)])
    cx.parts.append(pt.Part("Cape", P, F, UVL, W, "cape"))


def p_quiver(cx, o):
    add_mat(cx, "leather_acc", mt.leather_shader(o.get("color", [0.25, 0.16, 0.09]), seed=61), size=256, rough=0.7)
    h, t, _, _ = cx.body.bone("spine_03")
    c = np.array([0.0, h[1] + 0.04, -0.15])
    ax = np.array([0.22, 1.0, -0.12]); ax /= np.linalg.norm(ax)
    u = np.cross(ax, [0, 0, 1.0]); u /= np.linalg.norm(u)
    w = np.cross(ax, u)
    n, ns = 14, 4
    r = 0.048
    V, F = [], []
    for j in range(ns + 1):
        for i in range(n):
            ph = 2 * np.pi * i / n
            V.append(c + ax * (-0.16 + 0.52 * j / ns) + r * (np.cos(ph) * u + np.sin(ph) * w))
    for j in range(ns):
        for i in range(n):
            a = j * n + i
            F.append([a, a + 1 if (i + 1) % n else j * n, (a + 1 if (i + 1) % n else j * n) + n, a + n])
    # flechas
    n0 = len(V)
    for k in range(5):
        ang = k * 1.26
        off = r * 0.55 * (np.cos(ang) * u + np.sin(ang) * w)
        base = c + ax * 0.34 + off
        tip = base + ax * (0.13 + 0.02 * k)
        side = np.cross(ax, [0, 1, 0]) * 0.012
        i0 = len(V)
        V += [base - side, base + side, tip + side * 0.2, tip - side * 0.2]
        F.append([i0, i0 + 1, i0 + 2, i0 + 3])
    V = np.array(V)
    W = [[("spine_03", 1.0)]] * len(V)
    cx.parts.append(custom_part(cx, "Quiver", V, F, W, "leather_acc", (0, 1), axes=(0, 1)))
    add_mat(cx, "leather", mt.leather_shader([0.2, 0.13, 0.08], seed=13), rough=0.7)
    m = cx.body.region(("spine_",), ymin=cx.pelvis_y + 0.1, ymax=cx.shoulder_y - 0.04)
    m &= np.abs(cx.V[:, 0]) < 0.07
    # alca diagonal simplificada: faixa
    diag = np.abs((cx.V[:, 0] - 0.0) * 2.2 - (cx.V[:, 1] - cx.pelvis_y - 0.2)) < 0.035
    cx.parts.append(shell(cx, "Strap", cx.body.region(("spine_", "clavicle_"), ymin=cx.pelvis_y + 0.08, ymax=cx.shoulder_y)
                          & (np.abs((cx.V[:, 0] * 1.6) - (cx.V[:, 1] - cx.pelvis_y - 0.28) * 0.9) < 0.03), 0.014, "leather"))


BUILDERS = {
    "tunic": p_tunic, "trousers": p_trousers, "boots": p_boots, "gloves": p_gloves, "bracers": p_bracers,
    "belt": p_belt, "cuirass": p_cuirass, "fur_mantle": p_fur_mantle, "pauldrons": p_pauldrons,
    "helmet": p_helmet, "hair": p_hair, "beard": p_beard, "hood": p_hood, "robe": p_robe, "cape": p_cape,
    "quiver": p_quiver,
}


def build(body, spec):
    cx = Ctx(body, spec)
    cx.parts.append(pt.body_part(body))
    add_mat(cx, "skin", mt.skin_shader(body, spec), size=1024, rough=0.62, double=False)
    eyes = spec.get("eyes", {})
    for side in ("l", "r"):
        c = body.joint(f"joint-{side}-eye")
        P, F, UVL = pt.uv_sphere(c, 0.0118)
        cx.parts.append(pt.Part(f"Eye_{side.upper()}", P, F, UVL, [[("head", 1.0)]] * len(P), "eye"))
    cx.matdefs["eye"] = dict(shader=None, fixed_image=mt.eye_texture(256, eyes.get("iris", [0.30, 0.20, 0.10])),
                             size=256, rough=0.12, metal=0.0, double=False)
    for o in spec.get("outfit", []):
        BUILDERS[o["type"]](cx, o)
    return cx.parts, cx.matdefs
