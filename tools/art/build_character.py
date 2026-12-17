"""Gera um personagem humano riggado (MakeHuman CC0 + partes procedurais) e exporta GLB.

Uso (python do Blender/bpy 5.x):
  python tools/art/build_character.py data/art/characters/warrior.json OUT_DIR [--no-anim] [--tex 1024]
Gera OUT_DIR/<id>.glb e OUT_DIR/<id>.blend (blend so em disco local; nao versionar).
"""
import argparse
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
os.environ.setdefault("PYTHONDONTWRITEBYTECODE", "1")
sys.dont_write_bytecode = True

import numpy as np
import bpy
import common
import materials as mt
import parts as pt
import texgen as tg
import outfit


def to_bl(p):
    p = np.asarray(p, dtype=np.float64)
    return np.stack([p[..., 0], -p[..., 2], p[..., 1]], axis=-1)


def clean():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_armature(body, name):
    arm = bpy.data.armatures.new(name + "_Armature")
    obj = bpy.data.objects.new(name + "_Rig", arm)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    order = []

    def depth(n):
        d = 0
        while body.bones[n][3]:
            n = body.bones[n][3]
            d += 1
        return d
    order = sorted(body.bones, key=depth)
    eb = {}
    for bn in order:
        h, t, roll, par = body.bone(bn)
        h, t = to_bl(h), to_bl(t)
        if np.linalg.norm(t - h) < 1e-3:
            t = h + np.array([0, 0, 0.02])
        e = arm.edit_bones.new(bn)
        e.head, e.tail, e.roll = h.tolist(), t.tolist(), roll
        eb[bn] = e
        if par:
            e.parent = eb[par]
    bpy.ops.object.mode_set(mode="OBJECT")
    return obj


def make_part_object(part, arm_obj, mats):
    V = to_bl(part.V)
    me = bpy.data.meshes.new(part.name)
    me.from_pydata(V.tolist(), [], part.F)
    me.update()
    uvl = me.uv_layers.new(name="UVMap")
    uvl.data.foreach_set("uv", part.UVL.reshape(-1).tolist())
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(mats[part.mat])
    ob = bpy.data.objects.new(part.name, me)
    bpy.context.scene.collection.objects.link(ob)
    for bn in sorted({b for lst in part.W for b, _ in lst}):
        ob.vertex_groups.new(name=bn)
    vg = ob.vertex_groups
    for i, lst in enumerate(part.W):
        for bn, w in lst:
            vg[bn].add([i], float(w), "REPLACE")
    ob.parent = arm_obj
    mod = ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj
    return ob


def make_material(name, tex_path, mr_path, rough, metal, emissive=None, double=True, alpha=False):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    if tex_path:
        img = bpy.data.images.load(tex_path)
        img.pack()
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = img
        nt.links.new(t.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if mr_path:
        img = bpy.data.images.load(mr_path)
        img.colorspace_settings.name = "Non-Color"
        img.pack()
        t2 = nt.nodes.new("ShaderNodeTexImage")
        t2.image = img
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(t2.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    m.use_backface_culling = not double
    return m


def bake_materials(parts_list, matdefs, body, spec, outdir, size):
    """Cria textura por material (usa todas as partes que o referenciam)."""
    os.makedirs(outdir, exist_ok=True)
    mats = {}
    for mname, md in matdefs.items():
        ps = [p for p in parts_list if p.mat == mname]
        if not ps:
            continue
        sz = md.get("size", size)
        uvt, pos = [], []
        for p in ps:
            u, q = p.tri_arrays()
            uvt.append(u)
            pos.append(q)
        uvt = np.concatenate(uvt)
        pos = np.concatenate(pos)
        t0 = time.time()
        if md.get("fixed_image") is not None:
            img = md["fixed_image"]
        else:
            img = tg.bake(uvt, pos, md["shader"], sz)
        tp = os.path.join(outdir, f"{spec['id']}_{mname}_basecolor.png")
        tg.save_png(img, tp)
        mp = None
        if md.get("mr") is not None:
            mimg = tg.bake(uvt, pos, md["mr"], sz // 2)
            mp = os.path.join(outdir, f"{spec['id']}_{mname}_mr.png")
            tg.save_png(mimg, mp)
        print(f"  tex {mname}: {sz}px em {time.time()-t0:.1f}s", flush=True)
        mats[mname] = make_material(f"{spec['id']}_{mname}", tp, mp, md.get("rough", 0.8), md.get("metal", 0.0),
                                    double=md.get("double", True))
    return mats


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("spec")
    ap.add_argument("outdir")
    ap.add_argument("--no-anim", action="store_true")
    ap.add_argument("--tex", type=int, default=1024)
    ap.add_argument("--anim-src", default=None, help="GLB KayKit fonte das animacoes")
    ap.add_argument("--blend-only", action="store_true")
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    T0 = time.time()
    spec = common.load_spec(a.spec)
    cid = spec["id"]
    os.makedirs(a.outdir, exist_ok=True)
    body = common.Body(spec)
    print(f"[{cid}] corpo: {body.ntargets} targets, altura {body.height():.3f} m", flush=True)
    clean()
    arm_obj = make_armature(body, cid)
    plist, matdefs = outfit.build(body, spec)
    mats = bake_materials(plist, matdefs, body, spec, os.path.join(a.outdir, "tex_" + cid), a.tex)
    for p in plist:
        make_part_object(p, arm_obj, mats)
    arm_obj.name = "Armature"
    arm_obj.data.name = "Armature"
    bpy.context.scene["eldervale_id"] = cid
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(a.outdir, cid + ".blend"))
    print(f"[{cid}] malha/rig prontos em {time.time()-T0:.1f}s", flush=True)
    if not a.blend_only:
        import export_glb
        export_glb.run(arm_obj, os.path.join(a.outdir, cid + ".glb"), spec, None if a.no_anim else a.anim_src)
    print(f"[{cid}] total {time.time()-T0:.1f}s")


if __name__ == "__main__":
    main()
