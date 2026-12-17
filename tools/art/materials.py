"""Shaders procedurais de textura (cor base e metal/rugosidade). Todos: P(N,3) metros gltf -> (N,3) 0..1."""
import numpy as np
import texgen as tg

fbm, vnoise, mix = tg.fbm, tg.vnoise, tg.mix


def _g(P, c, r):
    d = np.linalg.norm(P - np.asarray(c), axis=1)
    return np.exp(-(d / r) ** 2)


def skin_shader(body, spec):
    sk = spec.get("skin", {})
    tone = np.array(sk.get("tone", [0.80, 0.60, 0.48]))
    dirt = sk.get("dirt", 0.25)
    seed = sk.get("seed", 1)
    le = body.joint("joint-l-eye")
    re = body.joint("joint-r-eye")
    ec = (le + re) / 2
    hh = body.height()
    scars = sk.get("scars", [])
    hair_c = np.array(spec.get("hair", {}).get("color", [0.10, 0.07, 0.05]))
    male = spec["body"].get("gender", 0.5) > 0.5
    lh, rh = body.joint("joint-l-hand") if "joint-l-hand" in body.base.vgroups else None, None
    wr = [body.bone("hand_l")[0], body.bone("hand_r")[0]]
    fo = [body.bone("foot_l")[0], body.bone("foot_r")[0]]

    def shader(P):
        n1 = fbm(P * 7, 4, seed)
        n2 = fbm(P * 40, 3, seed + 5)
        pore = vnoise(P * 380, seed + 9)
        c = np.tile(tone, (len(P), 1))
        c = c * (0.90 + 0.20 * n1)[:, None]
        c = c * (0.97 + 0.06 * pore)[:, None]
        # tom mais frio nas partes mais baixas/sombreadas e vermelhidao
        red = np.array([0.95, 0.45, 0.40])
        nose = ec + np.array([0, -0.040, 0.050])
        cheek_l = ec + np.array([0.035, -0.040, 0.020])
        cheek_r = ec + np.array([-0.035, -0.040, 0.020])
        r = _g(P, nose, 0.020) * 0.35 + _g(P, cheek_l, 0.030) * 0.22 + _g(P, cheek_r, 0.030) * 0.22
        ear_l = ec + np.array([0.082, -0.015, -0.045])
        ear_r = ec + np.array([-0.082, -0.015, -0.045])
        r += (_g(P, ear_l, 0.025) + _g(P, ear_r, 0.025)) * 0.25
        c = mix(c, c * red / 0.95, np.clip(r, 0, 0.6))
        # labios
        mouth = ec + np.array([0, -0.072, 0.050])
        dm = (((P[:, 0] - mouth[0]) / 0.024) ** 2 + ((P[:, 1] - mouth[1]) / 0.0075) ** 2)
        lips = np.exp(-dm) * (P[:, 2] > mouth[2] - 0.03)
        c = mix(c, np.array([0.55, 0.28, 0.26]) * (tone.mean() / 0.6), np.clip(lips * 0.9, 0, 1))
        # sobrancelhas
        for e in (le, re):
            for k in range(1):
                bx = (P[:, 0] - e[0])
                by = (P[:, 1] - (e[1] + 0.017 - 0.004 * (bx / 0.02) ** 2 + 0.25 * (bx * np.sign(e[0]))))
                brow = np.exp(-((bx / 0.018) ** 2 + (by / 0.0034) ** 2)) * (P[:, 2] > e[2] - 0.02)
                c = mix(c, hair_c * 0.8, np.clip(brow * 0.85, 0, 1))
        # sombra ao redor dos olhos
        for e in (le, re):
            c = c * (1 - 0.18 * _g(P, e + np.array([0, 0, 0.005]), 0.020))[:, None]
        # barba rala / pelos (homem)
        if male:
            fz = (1 / (1 + np.exp(-(P[:, 2] - ec[2] + 0.02) / 0.012))) * (1 / (1 + np.exp((P[:, 1] - ec[1] + 0.045) / 0.01))) * (1 / (1 + np.exp(-(P[:, 1] - ec[1] + 0.15) / 0.01)))
            stub = (vnoise(P * 700, seed + 3) > 0.45) * fz * sk.get("stubble", 0.35)
            c = mix(c, hair_c * 0.6 + 0.05, stub * 0.45)
            body_hair = (vnoise(P * 520, seed + 4) > 0.62) * (1 / (1 + np.exp((P[:, 1] - ec[1] + 0.2) / 0.03))) * 0.22
            c = mix(c, hair_c * 0.5 + 0.1, body_hair)
        # sujeira em maos, pes e na barra do corpo
        d = np.zeros(len(P))
        for h in wr + fo:
            d += _g(P, h, 0.10)
        d = np.clip(d, 0, 1) * (0.5 + 0.5 * n2) * dirt * 2.2
        c = mix(c, np.array([0.28, 0.20, 0.14]), np.clip(d, 0, 0.8))
        dirt_low = np.clip(1 - P[:, 1] / 0.5, 0, 1) * n2 * dirt
        c = mix(c, np.array([0.26, 0.19, 0.13]), np.clip(dirt_low, 0, 0.7))
        # cicatrizes
        for a, b in scars:
            a = np.array(a) * hh
            b = np.array(b) * hh
            ab = b - a
            t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
            dist = np.linalg.norm(P - (a + t[:, None] * ab), axis=1)
            sc = np.exp(-(dist / 0.0025) ** 2) * (0.7 + 0.3 * vnoise(P * 900, 3))
            c = mix(c, np.array([0.80, 0.55, 0.52]) * (tone.mean() / 0.6) * 0.9, np.clip(sc, 0, 1))
        return np.clip(c, 0, 1)
    return shader


def cloth_shader(color, color2=None, weave=1.0, dirt=0.25, trim=False, seed=2, stripe=None):
    color = np.array(color)
    color2 = np.array(color2 if color2 is not None else color * 0.6)

    def shader(P):
        n1 = fbm(P * 5, 4, seed)
        n2 = fbm(P * 90, 2, seed + 4)
        # trama: padrao de fios por interferencia de senos em y/x/z
        w = 0.5 + 0.5 * np.sin(P[:, 1] * 1800 + 2 * np.sin(P[:, 0] * 700)) * np.sin((P[:, 0] + P[:, 2]) * 1700)
        c = mix(color, color2, np.clip(n1 * 1.2 - 0.2, 0, 1))
        c = c * (1 - 0.08 * weave + 0.16 * weave * w)[:, None] * (0.92 + 0.16 * n2)[:, None]
        if stripe is not None:
            y0, y1, tc = stripe
            m = ((P[:, 1] > y0) & (P[:, 1] < y1)).astype(float)
            c = mix(c, np.array(tc), m * 0.9)
        d = np.clip(1 - P[:, 1] / 0.9, 0, 1) * fbm(P * 11, 3, seed + 7) * dirt * 1.6
        c = mix(c, np.array([0.17, 0.12, 0.08]), np.clip(d, 0, 0.7))
        return np.clip(c, 0, 1)
    return shader


def leather_shader(color, wear=0.35, seed=3):
    color = np.array(color)

    def shader(P):
        n1 = fbm(P * 9, 4, seed)
        grain = vnoise(P * 260, seed + 1) * vnoise(P * 130, seed + 2)
        c = color * (0.78 + 0.45 * n1)[:, None] * (0.88 + 0.24 * grain)[:, None]
        w = np.clip((fbm(P * 17, 3, seed + 5) - 0.55) * 3.5, 0, 1) * wear
        c = mix(c, color * 1.6 + 0.08, w * 0.6)
        crack = np.clip((vnoise(P * 60, seed + 8) - 0.78) * 8, 0, 1)
        c = c * (1 - 0.45 * crack)[:, None]
        return np.clip(c, 0, 1)
    return shader


def metal_shader(color, rust=0.2, seed=4, rivets=True):
    color = np.array(color)

    def shader(P):
        n1 = fbm(P * 6, 4, seed)
        scr = vnoise(np.stack([P[:, 0] * 900, P[:, 1] * 30, P[:, 2] * 900], 1), seed + 2)
        c = color * (0.70 + 0.55 * n1)[:, None]
        c = mix(c, color * 1.5, np.clip((scr - 0.72) * 5, 0, 1) * 0.5)
        r = np.clip((fbm(P * 14, 4, seed + 6) - 0.5 + rust * 0.5) * 3, 0, 1) * rust
        c = mix(c, np.array([0.38, 0.2, 0.1]), np.clip(r, 0, 0.8))
        return np.clip(c, 0, 1)
    return shader


def metal_mr_shader(rough=0.5, metal=1.0, rust=0.2, seed=4):
    """Retorna (N,3): R=ao(1) G=rugosidade B=metalico (convencao glTF)."""
    def shader(P):
        n = fbm(P * 14, 4, seed + 6)
        r = np.clip((n - 0.5 + rust * 0.5) * 3, 0, 1) * rust
        rg = np.clip(rough + 0.25 * (fbm(P * 8, 3, seed) - 0.5) + r * 0.4, 0.15, 1)
        m = np.clip(metal * (1 - r * 1.2), 0, 1)
        return np.stack([np.ones(len(P)), rg, m], axis=1)
    return shader


def hair_shader(color, seed=5, gray=0.0):
    color = np.array(color)

    def shader(P):
        # fios: ruido muito esticado na vertical (y)
        q = np.stack([P[:, 0] * 520, P[:, 1] * 22, P[:, 2] * 520], 1)
        s = vnoise(q, seed)
        b = fbm(P * 12, 3, seed + 1)
        c = color * (0.55 + 0.9 * s)[:, None] * (0.8 + 0.4 * b)[:, None]
        c = mix(c, np.array([0.7, 0.68, 0.65]), np.clip(gray * (s * b * 2 - 0.4), 0, 1))
        return np.clip(c, 0, 1)
    return shader


def eye_texture(size, iris=(0.30, 0.20, 0.10)):
    """Textura do olho em UV planar: centro = iris/pupila."""
    ys, xs = np.mgrid[0:size, 0:size]
    u = (xs + 0.5) / size - 0.5
    v = 0.5 - (ys + 0.5) / size
    r = np.sqrt(u * u + v * v) * 2   # 0 centro .. 1 borda (equador)
    ang = np.arctan2(v, u)
    iris = np.array(iris)
    sclera = np.array([0.88, 0.84, 0.80])
    img = np.zeros((size, size, 3))
    img[:] = sclera
    veins = np.clip(vnoise(np.stack([ang * 6, r * 9, ang * 0], 2).reshape(-1, 3), 4).reshape(size, size) - 0.62, 0, 1)
    img = img * (1 - 0.5 * veins[..., None]) + np.array([0.7, 0.2, 0.2]) * (0.5 * veins[..., None])
    ir = 0.34
    fib = 0.6 + 0.6 * vnoise(np.stack([ang * 9, r * 14, ang * 0], 2).reshape(-1, 3), 8).reshape(size, size)
    m_i = (r < ir)
    col = iris[None, None, :] * fib[..., None] * (0.55 + 0.9 * np.clip(r / ir, 0, 1))[..., None]
    col = np.where((r > ir * 0.88)[..., None], col * 0.45, col)
    img = np.where(m_i[..., None], col, img)
    img = np.where((r < ir * 0.38)[..., None], np.array([0.01, 0.01, 0.01]), img)
    img = np.where(((r > ir) & (r < ir + 0.03))[..., None], img * 0.6, img)
    return (np.clip(img, 0, 1) * 255 + .5).astype(np.uint8)
