"""Sintese de texturas 100% procedural (numpy + Pillow). Codigo proprio, sem assets externos.

Idea: rasteriza os triangulos no espaco UV interpolando a posicao 3D (rest pose), e
avalia um 'shader' de cor em 3D por pixel. Ruido 3D => sem emendas de UV.
"""
import numpy as np
from PIL import Image


def _hash3(ix, iy, iz, seed):
    h = (ix * 374761393 + iy * 668265263 + iz * 2147483647 + seed * 1274126177) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    h = h ^ (h >> 16)
    return (h & 0xFFFF).astype(np.float64) / 65535.0


def vnoise(p, seed=0):
    """Value noise 3D suave. p: (N,3) -> (N,) em [0,1]."""
    p = np.asarray(p, dtype=np.float64)
    i = np.floor(p).astype(np.int64)
    f = p - i
    f = f * f * (3 - 2 * f)
    acc = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                acc = acc + w * _hash3(i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz, seed)
    return acc


def fbm(p, octaves=4, seed=0, lac=2.0, gain=0.5):
    a, tot, amp, q = 0.0, 0.0, 1.0, np.asarray(p, dtype=np.float64)
    for o in range(octaves):
        a = a + amp * vnoise(q, seed + o * 17)
        tot += amp
        amp *= gain
        q = q * lac
    return a / tot


def rasterize(uv_tris, attrs, size):
    """uv_tris: (T,3,2) em [0,1]; attrs: (T,3,K) por vertice. Retorna (size,size,K) e mascara."""
    K = attrs.shape[2]
    img = np.zeros((size, size, K), dtype=np.float32)
    mask = np.zeros((size, size), dtype=bool)
    px = uv_tris.copy()
    px[:, :, 0] *= size
    px[:, :, 1] = (1.0 - px[:, :, 1]) * size
    for t in range(len(px)):
        a, b, c = px[t]
        x0 = max(int(np.floor(min(a[0], b[0], c[0]))) - 1, 0)
        x1 = min(int(np.ceil(max(a[0], b[0], c[0]))) + 1, size - 1)
        y0 = max(int(np.floor(min(a[1], b[1], c[1]))) - 1, 0)
        y1 = min(int(np.ceil(max(a[1], b[1], c[1]))) + 1, size - 1)
        if x1 < x0 or y1 < y0:
            continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-9:
            continue
        l1 = ((b[1] - c[1]) * (xs - c[0]) + (c[0] - b[0]) * (ys - c[1])) / den
        l2 = ((c[1] - a[1]) * (xs - c[0]) + (a[0] - c[0]) * (ys - c[1])) / den
        l3 = 1 - l1 - l2
        eps = -0.02
        m = (l1 >= eps) & (l2 >= eps) & (l3 >= eps)
        if not m.any():
            continue
        val = (l1[..., None] * attrs[t, 0] + l2[..., None] * attrs[t, 1] + l3[..., None] * attrs[t, 2])
        sub = img[y0:y1 + 1, x0:x1 + 1]
        sub[m] = val[m]
        mask[y0:y1 + 1, x0:x1 + 1] |= m
    return img, mask


def dilate(img, mask, iters=4):
    """Estende cor para fora das ilhas (evita costuras no mipmap)."""
    img = img.copy()
    mask = mask.copy()
    for _ in range(iters):
        acc = np.zeros_like(img)
        cnt = np.zeros(mask.shape, dtype=np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            m2 = np.roll(mask, (dy, dx), (0, 1))
            i2 = np.roll(img, (dy, dx), (0, 1))
            acc += i2 * m2[..., None]
            cnt += m2
        new = (~mask) & (cnt > 0)
        img[new] = acc[new] / cnt[new][:, None]
        mask = mask | new
    return img


def bake(uv_tris, pos_tris, shader, size=1024, dil=6):
    """shader(P[N,3]) -> (N,C) em [0,1]. Retorna uint8 (size,size,C)."""
    pos, mask = rasterize(uv_tris, pos_tris, size)
    ys, xs = np.nonzero(mask)
    P = pos[ys, xs].astype(np.float64)
    col = np.asarray(shader(P), dtype=np.float32)
    C = col.shape[1]
    out = np.zeros((size, size, C), dtype=np.float32)
    out[ys, xs] = col
    out = dilate(out, mask, dil)
    return (np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8)


def save_png(arr, path):
    mode = {3: "RGB", 4: "RGBA", 1: "L"}[arr.shape[2]]
    Image.fromarray(arr if arr.shape[2] > 1 else arr[:, :, 0], mode).save(path, optimize=True)


def mix(a, b, t):
    t = np.asarray(t)[:, None] if np.ndim(t) == 1 else t
    return a * (1 - t) + b * t
