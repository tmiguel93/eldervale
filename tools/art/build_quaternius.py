"""Personagem = pecas Quaternius (CC0, esqueleto 65->53 juntas) + cabeca/antebracos/maos MakeHuman (CC0) -> GLB (LOD0 + LOD1).

Uso (python do Blender/bpy 5.x):
  python tools/art/build_quaternius.py data/art/characters/warrior.json OUT_DIR [--anim-src Knight.glb] [--tex 1024] [--no-anim]
Requer spec com bloco "quaternius" (ver docs/ART_PIPELINE.md). Gera OUT_DIR/<id>.glb (22 clipes), <id>_lod1.glb, <id>.anim.json.
Metodo: ver DEC-0044. O esqueleto final e o do Quaternius (T-pose) renomeado para os 53 nomes do pipeline
(Head->head, root->Root, *_leaf removidos); a malha MakeHuman (cabeca, pescoco, antebracos, maos, olhos, cabelo, barba)
e deformada para o espaco Quaternius por LBS osso-a-osso (translacao+rotacao por frame+escala) e re-pesada nos mesmos nomes.
"""
import argparse
import copy
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
os.environ.setdefault("PYTHONDONTWRITEBYTECODE", "1")
sys.dont_write_bytecode = True

import numpy as np
import bpy
from PIL import Image, ImageDraw, ImageFilter

import common
import outfit
import quaternius as qt
import build_character as bc
import export_glb

REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
QDIR = os.path.join(REPO, "assets", "third_party", "quaternius_outfits_fantasy")
HAND_PREFIX = ("hand_", "index_", "middle_", "ring_", "pinky_", "thumb_")
DEFAULT_KEEP = ("head", "neck_01", "lowerarm_") + HAND_PREFIX
to_bl = bc.to_bl


# ------------------------------------------------------------------ esqueleto
def q_name(n):
    return {"head": "Head", "Root": "root"}.get(n, n)


def make_q_armature(skel, cid):
    arm = bpy.data.armatures.new("Armature")
    obj = bpy.data.objects.new("Rig", arm)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    children = {}
    for n, d in skel.items():
        children.setdefault(d["parent"], []).append(n)
    pref = {"pelvis": "spine_01", "spine_03": "neck_01", "root": "pelvis", "pelvis_": None}
    for s in ("l", "r"):
        pref[f"hand_{s}"] = f"middle_01_{s}"

    def depth(n):
        d = 0
        while skel[n]["parent"]:
            n = skel[n]["parent"]
            d += 1
        return d
    eb = {}
    for n in sorted(skel, key=depth):
        if qt.is_leaf(n):
            continue
        h = skel[n]["pos"]
        ch = children.get(n, [])
        if n == "root":
            t = h + np.array([0, 0.05, 0])
        elif n in pref and pref[n] in skel:
            t = skel[pref[n]]["pos"]
        elif ch:
            t = skel[ch[0]]["pos"]
        else:
            t = h + np.array([0, 0.12, 0])
        if np.linalg.norm(t - h) < 1e-3:
            t = h + np.array([0, 0.02, 0])
        nm = qt.map_name(n)
        e = arm.edit_bones.new(nm)
        e.head, e.tail = to_bl(h).tolist(), to_bl(t).tolist()
        p = skel[n]["parent"]
        if p:
            e.parent = eb[qt.map_name(p)]
        eb[nm] = e
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.name = "Armature"
    return obj


# ------------------------------------------------------------------ warp MH -> Q
def _frame(x, hint):
    x = x / np.linalg.norm(x)
    z = np.cross(x, hint)
    z /= np.linalg.norm(z)
    y = np.cross(z, x)
    return np.stack([x, y, z], axis=1)


def build_transforms(body, skel, head_scale, head_offset=np.zeros(3)):
    def m(n):
        return body.bone(n)[0]

    def q(n):
        return skel[q_name(n)]["pos"]
    T = {}
    for n in body.bones:
        T[n] = (np.eye(3), 1.0, m(n), q(n))
    for sd in ("l", "r"):
        hm, hq = m(f"hand_{sd}"), q(f"hand_{sd}")
        mid_m, mid_q = m(f"middle_01_{sd}"), q(f"middle_01_{sd}")
        hint_m = m(f"thumb_01_{sd}") - hm
        hint_q = q(f"thumb_01_{sd}") - hq
        Rh = _frame(mid_q - hq, hint_q) @ _frame(mid_m - hm, hint_m).T
        sh = np.linalg.norm(mid_q - hq) / np.linalg.norm(mid_m - hm)
        for n in body.bones:
            if n.startswith(HAND_PREFIX) and n.endswith("_" + sd):
                T[n] = (Rh, sh, hm, hq)
        lm, lq = m(f"lowerarm_{sd}"), q(f"lowerarm_{sd}")
        sf = float(np.clip(np.linalg.norm(hq - lq) / np.linalg.norm(hm - lm), 0.85, 1.2))
        Rf = _frame(hq - lq, hint_q) @ _frame(hm - lm, hint_m).T
        T[f"lowerarm_{sd}"] = (Rf, sf, lm, lq)
        um, uq = m(f"upperarm_{sd}"), q(f"upperarm_{sd}")
        Ru = _frame(lq - uq, hint_q) @ _frame(lm - um, hint_m).T
        T[f"upperarm_{sd}"] = (Ru, 1.0, um, uq)
    T["head"] = (np.eye(3), head_scale, m("head"), q("head") + head_offset)
    return T


def warp(V, W, T):
    out = np.zeros_like(V)
    for i, (v, wl) in enumerate(zip(V, W)):
        acc = np.zeros(3)
        for b, w in wl:
            R, s, hm, hq = T[b]
            acc += w * (hq + s * (R @ (v - hm)))
        out[i] = acc
    return out


# ------------------------------------------------------------------ MH part -> malha triangulada (vertices divididos por UV)
def trim_mh(part, keep):
    dom = []
    for wl in part.W:
        dom.append(wl[0][0] if wl else "")
    ok = np.array([any(d.startswith(p) for p in keep) for d in dom])
    sel = [f for f in part.F if all(ok[v] for v in f)]
    loops = []
    k = 0
    for f in part.F:
        if all(ok[v] for v in f):
            loops.extend(range(k, k + len(f)))
        k += len(f)
    part.F = sel
    part.UVL = part.UVL[loops]
    return part


def part_to_mesh(part, keep_all=False):
    """Part (polys + UV por loop) -> (V,N,UV,F,wl) com vertices divididos por (vertice,uv); normais por posicao."""
    key = {}
    V, UV, wl, F = [], [], [], []
    k = 0
    for f in part.F:
        ids = []
        for j, v in enumerate(f):
            uv = tuple(np.round(part.UVL[k + j], 6))
            kk = (v, uv)
            if kk not in key:
                key[kk] = len(V)
                V.append(part.V[v])
                UV.append(uv)
                wl.append(part.W[v])
            ids.append(key[kk])
        k += len(f)
        for i in range(1, len(ids) - 1):
            F.append([ids[0], ids[i], ids[i + 1]])
    V = np.array(V, dtype=np.float32)
    UV = np.array(UV, dtype=np.float32)
    F = np.array(F, dtype=np.int64)
    # UV do Part esta em convencao Blender (v para cima); o glTF usa v para baixo
    UV[:, 1] = 1.0 - UV[:, 1]
    return V, UV, F, wl


def vertex_normals(V, F):
    fn = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    keys = {}
    pid = np.array([keys.setdefault(tuple(np.round(v, 5)), len(keys)) for v in V])
    acc = np.zeros((len(keys), 3))
    for k in range(3):
        np.add.at(acc, pid[F[:, k]], fn)
    acc /= np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-12)
    return acc[pid].astype(np.float32)


# ------------------------------------------------------------------ texturas Quaternius
def tri_mask(UV, F, size):
    im = Image.new("L", (size, size), 0)
    dr = ImageDraw.Draw(im)
    for t in F:
        dr.polygon([(float(UV[i, 0]) * size, float(UV[i, 1]) * size) for i in t], fill=255)
    return im.filter(ImageFilter.MaxFilter(5))


def tint_atlas(atlas, regions, size, seed=1):
    """regions: lista (mask PIL, tint dict). Retorna array float (size,size,3)."""
    img = Image.open(os.path.join(QDIR, f"T_{atlas}_BaseColor.png")).convert("RGB")
    if img.size[0] != size:
        img = img.resize((size, size), Image.LANCZOS)
    a = np.asarray(img, dtype=np.float32) / 255.0
    rng = np.random.default_rng(seed)
    n = rng.random((size // 32, size // 32)).astype(np.float32)
    nz = np.asarray(Image.fromarray((n * 255).astype(np.uint8)).resize((size, size), Image.BICUBIC).filter(
        ImageFilter.GaussianBlur(size / 80)), dtype=np.float32) / 255.0
    for mask, t in regions:
        m = (np.asarray(mask.resize((size, size)), dtype=np.float32) / 255.0)[..., None]
        gray = (a * np.array([0.299, 0.587, 0.114], dtype=np.float32)).sum(-1, keepdims=True)
        o = gray + (a - gray) * t.get("sat", 1.0)
        o = o * np.array(t.get("mult", [1, 1, 1]), dtype=np.float32) + t.get("lift", 0.0)
        o = o * (1.0 - t.get("wear", 0.15) * nz[..., None])
        a = a * (1 - m) + np.clip(o, 0, 1) * m
    return a


def save_png(a, path, size=None):
    im = Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
    if size and im.size[0] != size:
        im = im.resize((size, size), Image.LANCZOS)
    im.save(path, optimize=True)


def q_material(name, color, orm, normal):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]

    def tex(path, nc):
        img = bpy.data.images.load(path)
        if nc:
            img.colorspace_settings.name = "Non-Color"
        img.pack()
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = img
        return t
    nt.links.new(tex(color, False).outputs["Color"], bsdf.inputs["Base Color"])
    t2 = tex(orm, True)
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(t2.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = 0.8
    nt.links.new(tex(normal, True).outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    m.use_backface_culling = False
    return m


# ------------------------------------------------------------------ objetos Blender
def make_obj(name, V, Nn, UV, F, wl, mat, arm_obj):
    me = bpy.data.meshes.new(name)
    me.from_pydata(to_bl(V.astype(np.float64)).tolist(), [], F.tolist())
    me.update()
    uvl = me.uv_layers.new(name="UVMap")
    uv = UV[F.reshape(-1)].astype(np.float64).copy()
    uv[:, 1] = 1.0 - uv[:, 1]
    uvl.data.foreach_set("uv", uv.reshape(-1).tolist())
    for p in me.polygons:
        p.use_smooth = True
    try:
        me.normals_split_custom_set_from_vertices(to_bl(Nn.astype(np.float64)).tolist())
    except Exception as e:  # noqa
        print("  aviso normais:", e)
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    for bn in sorted({b for l in wl for b, _ in l}):
        ob.vertex_groups.new(name=bn)
    for i, l in enumerate(wl):
        for bn, w in l:
            ob.vertex_groups[bn].add([i], float(w), "REPLACE")
    ob.parent = arm_obj
    mod = ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj
    return ob


def tri_count(meshes):
    return sum(len(m["F"]) for m in meshes)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("spec")
    ap.add_argument("outdir")
    ap.add_argument("--anim-src", default=None)
    ap.add_argument("--tex", type=int, default=1024)
    ap.add_argument("--no-anim", action="store_true")
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    T0 = time.time()
    spec = common.load_spec(a.spec)
    cid = spec["id"]
    qs = spec["quaternius"]
    os.makedirs(a.outdir, exist_ok=True)
    texdir = os.path.join(a.outdir, "tex_" + cid)
    os.makedirs(texdir, exist_ok=True)

    # 1) MakeHuman: corpo + olhos + cabelo/barba procedurais; aparar corpo
    body = common.Body(spec)
    spec_mh = copy.deepcopy(spec)
    spec_mh["outfit"] = qs.get("procedural", [])
    mh_parts, matdefs = outfit.build(body, spec_mh)
    split = []
    for p in mh_parts:
        if p.name == "Body":
            keep = tuple(qs.get("mh_keep", DEFAULT_KEEP))
            head_keep = tuple(k for k in keep if k in ("head", "neck_01"))
            limb_keep = tuple(k for k in keep if k not in ("head", "neck_01"))
            for nm, kp in (("Head", head_keep), ("Limbs", limb_keep)):
                if kp:
                    c = copy.copy(p)
                    c.F, c.UVL = list(p.F), p.UVL.copy()
                    c.name = nm
                    split.append(trim_mh(c, kp))
        else:
            split.append(p)
    mh_parts = split
    MH_RATIO = {"Head": (qs.get("head_ratio", 0.5), 0.25), "Limbs": (0.35, 0.2), "Eye_L": (0.3, 0.3), "Eye_R": (0.3, 0.3)}
    # 2) Q: partes
    loaded = []
    for ps in qs["parts"]:
        p = qt.load_part(os.path.join(QDIR, ps["part"] + ".gltf"))
        loaded.append((ps, p))
    skel = loaded[0][1]["skel"]
    T = build_transforms(body, skel, qs.get("head_scale", 1.15), np.array(qs.get("head_offset", [0, 0, 0]), dtype=np.float64))
    clean_ok = set(qt.map_name(n) for n in skel if not qt.is_leaf(n))
    assert clean_ok == set(body.bones), f"ossos diferentes: {clean_ok ^ set(body.bones)}"

    bc.clean()
    arm_obj = make_q_armature(skel, cid)

    # 3) texturas
    mats_skin = bc.bake_materials(mh_parts, matdefs, body, spec, texdir, a.tex)
    atlas_regions = {}
    qmeshes = []
    for ps, p in loaded:
        atlas = "Peasant" if "Peasant" in p["name"] else "Ranger"
        wl = qt.vertex_bone_lists(p)
        F = p["F"]
        if ps.get("drop_bones"):
            dom = qt.dominant(wl)
            bad = np.array([any((d or "").startswith(x) for x in ps["drop_bones"]) for d in dom])
            keepf = ~bad[F].all(axis=1)
        else:
            keepf = np.ones(len(F), bool)
        atlas_regions.setdefault(atlas, []).append((tri_mask(p["UV"], p["F"], 2048), ps.get("tint", {"sat": 0.8})))
        V, Nn, UV, F2, wl2 = qt.compact(p["V"], p["Nn"], p["UV"], F, wl, keepf)
        if ps.get("mirror"):  # espelha em X (ex.: ombreira so existe de um lado no pacote)
            V, Nn, F2 = V.copy(), Nn.copy(), F2[:, ::-1].copy()
            V[:, 0] *= -1
            Nn[:, 0] *= -1
            sw = lambda b: b[:-2] + ("_r" if b.endswith("_l") else "_l") if b.endswith(("_l", "_r")) else b
            wl2 = [[(sw(b), w) for b, w in l] for l in wl2]
            ps = dict(ps, part=ps["part"] + "_mirror")
            p = dict(p, name=p["name"] + "_mirror")
        qmeshes.append(dict(name=p["name"], atlas=atlas, V=V, Nn=Nn, UV=UV, F=F2, wl=wl2, ratio=ps.get("ratio", 1.0),
                            lock=ps.get("lock_border", True), weld=ps.get("weld_uv", False), sloppy=ps.get("sloppy", False)))
    pbr = {}
    for atlas, regs in atlas_regions.items():
        col = tint_atlas(atlas, regs, 2048, seed=len(cid))
        save_png(col, os.path.join(texdir, f"{cid}_{atlas}_color2048.png"))
        save_png(col, os.path.join(texdir, f"{cid}_{atlas}_color1024.png"), 1024)
        for k in ("ORM", "Normal"):
            im = Image.open(os.path.join(QDIR, f"T_{atlas}_{k}.png")).convert("RGB")
            im.save(os.path.join(texdir, f"{cid}_{atlas}_{k}1024.png"))
            im.resize((512, 512), Image.LANCZOS).save(os.path.join(texdir, f"{cid}_{atlas}_{k}512.png"))
        pbr[atlas] = True

    # 4) MH -> espaco Q
    mh_meshes = []
    for p in mh_parts:
        V, UV, F, wl = part_to_mesh(p)
        V = warp(V.astype(np.float64), wl, T).astype(np.float32)
        wl2 = [[(b, w) for b, w in l] for l in wl]
        if p.name == "Head":  # base do pescoco MH e mais larga que a gola Quaternius: afunila para dentro
            ny = skel["neck_01"]["pos"]
            sq = qs.get("neck_squeeze", 0.6)
            t = np.clip((V[:, 1] - ny[1]) / 0.045, 0, 1)
            f = sq + (1 - sq) * t
            cz = ny[2] + 0.03
            V[:, 0] *= f
            V[:, 2] = cz + (V[:, 2] - cz) * f
        if p.name == "Head":  # remove trapezio/base do pescoco que aparece como "gola" espetada fora da roupa
            ny = skel["neck_01"]["pos"][1]
            cen = V[F].mean(axis=1)
            bad = cen[:, 1] < ny + 0.01
            V, _, UV, F, wl2 = qt.compact(V, V, UV, F, wl2, ~bad)
        mh_meshes.append(dict(name=p.name, mat=p.mat, V=V, UV=UV, F=F, wl=wl2, Nn=vertex_normals(V, F),
                               ratio=MH_RATIO.get(p.name, (1.0, 0.4))[0], r1=MH_RATIO.get(p.name, (1.0, 0.4))[1], lock=True))

    def lod_meshes(lod):
        out = []
        for m in qmeshes + mh_meshes:
            r = m["ratio"]
            if lod == 1:
                r = qs.get("lod1_ratio", 0.35) * (m["ratio"] if "atlas" in m else 1.0)
                if "atlas" not in m:
                    r = m["r1"]
            if r < 0.999:
                V, Nn, UV, F, wl = qt.simplify(m["V"], m["Nn"], m["UV"], m["F"], m["wl"], r,
                                               lock_border=m["lock"], error=0.05 if lod else 0.02, weld_uv=m.get("weld", False), sloppy=m.get("sloppy", False))
            else:
                V, Nn, UV, F, wl = m["V"], m["Nn"], m["UV"], m["F"], m["wl"]
            out.append(dict(m, V=V, Nn=Nn, UV=UV, F=F, wl=wl))
        return out

    def build_lod(lod):
        for o in [o for o in bpy.data.objects if o.type == "MESH"]:
            bpy.data.objects.remove(o, do_unlink=True)
        if lod == 1:
            for mt_ in list(bpy.data.materials):
                bpy.data.materials.remove(mt_)
        sz = 2048 if lod == 0 else 1024
        tsz = 1024 if lod == 0 else 512
        qm = {at: q_material(f"{cid}_{at.lower()}", os.path.join(texdir, f"{cid}_{at}_color{sz}.png"),
                             os.path.join(texdir, f"{cid}_{at}_ORM{tsz}.png"),
                             os.path.join(texdir, f"{cid}_{at}_Normal{tsz}.png")) for at in pbr}
        if lod == 0:
            sm = mats_skin
        else:
            sm = {}
            for mname, md in matdefs.items():
                tp = os.path.join(texdir, f"{cid}_{mname}_basecolor.png")
                if not os.path.exists(tp):
                    continue
                small = os.path.join(texdir, f"{cid}_{mname}_basecolor_lod1.png")
                Image.open(tp).convert("RGB").resize((max(64, md.get("size", a.tex) // 2),) * 2, Image.LANCZOS).save(small)
                mp = os.path.join(texdir, f"{cid}_{mname}_mr.png")
                mps = None
                if os.path.exists(mp):
                    mps = os.path.join(texdir, f"{cid}_{mname}_mr_lod1.png")
                    Image.open(mp).convert("RGB").resize((max(32, md.get("size", a.tex) // 4),) * 2).save(mps)
                sm[mname] = bc.make_material(f"{cid}_{mname}", small, mps, md.get("rough", 0.8), md.get("metal", 0.0), double=md.get("double", True))
        ms = lod_meshes(lod)
        for m in ms:
            mat = qm[m["atlas"]] if "atlas" in m else sm[m["mat"]]
            make_obj(m["name"], m["V"], m["Nn"], m["UV"], m["F"], m["wl"], mat, arm_obj)
        print(f"  LOD{lod}: {tri_count(ms)} triangulos, {sum(len(m['V']) for m in ms)} vertices", flush=True)
        return ms

    ms0 = build_lod(0)
    bpy.context.scene["eldervale_id"] = cid
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(a.outdir, cid + ".blend"))
    print(f"[{cid}] malha pronta em {time.time()-T0:.1f}s", flush=True)
    anim = None if a.no_anim else a.anim_src
    export_glb.run(arm_obj, os.path.join(a.outdir, cid + ".glb"), spec, anim, image_format="JPEG")
    ms1 = build_lod(1)
    export_glb.run(arm_obj, os.path.join(a.outdir, cid + "_lod1.glb"), spec, None, image_format="JPEG", manifest=False)
    print(f"[{cid}] total {time.time()-T0:.1f}s  LOD0={tri_count(ms0)} LOD1={tri_count(ms1)} tris")


if __name__ == "__main__":
    main()
