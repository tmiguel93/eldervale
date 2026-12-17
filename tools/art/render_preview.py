"""Renderiza previews de um GLB (importado de volta no Blender) para inspecao visual.
Uso: python render_preview.py in.glb out.png [--engine cycles|workbench] [--action NOME] [--frame N] [--views front,side,q] [--res 480]
"""
import argparse, math, os, sys
import bpy
from mathutils import Vector

ap = argparse.ArgumentParser()
ap.add_argument("glb"); ap.add_argument("out")
ap.add_argument("--engine", default="workbench")
ap.add_argument("--action", default=None)
ap.add_argument("--frame", type=int, default=0)
ap.add_argument("--views", default="front,q,back")
ap.add_argument("--res", type=int, default=480)
ap.add_argument("--samples", type=int, default=24)
ap.add_argument("--zoom", default="full")  # full | head | upper
a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=a.glb)
arm = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
if a.action and arm:
    act = bpy.data.actions.get(a.action)
    if act is None:
        print("acoes:", [x.name for x in bpy.data.actions]); sys.exit(2)
    arm.animation_data_create(); arm.animation_data.action = act
    bpy.context.scene.frame_set(a.frame)
    bpy.context.view_layer.update()
meshes = [o for o in bpy.data.objects if o.type == "MESH" and o.parent is not None]
for o in bpy.data.objects:
    if o.type == "MESH" and o.parent is None: o.hide_render = True
dg = bpy.context.evaluated_depsgraph_get()
pts = []
for o in meshes:
    e = o.evaluated_get(dg)
    mw = e.matrix_world
    pts += [mw @ Vector(c) for c in e.bound_box]
mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
ctr = (mn + mx) / 2
print("BBOX", mn, mx)
H = mx.z - mn.z
sc = bpy.context.scene
sc.render.resolution_x = a.res; sc.render.resolution_y = int(a.res * 1.25)
sc.render.image_settings.file_format = "PNG"
if a.engine == "cycles":
    sc.render.engine = "CYCLES"; sc.cycles.samples = a.samples; sc.cycles.device = "CPU"
    sc.cycles.use_denoising = False
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.09, 0.10, 0.12, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    for nm, loc, en, col in (("key", (2.5, -3, 3.5), 450, (1, .88, .72)), ("rim", (-3, 2.5, 2.8), 350, (.55, .7, 1)), ("fill", (-2.5, -2, 1.2), 120, (1, 1, 1))):
        l = bpy.data.lights.new(nm, "AREA"); l.energy = en; l.size = 2.0; l.color = col
        o = bpy.data.objects.new(nm, l); sc.collection.objects.link(o); o.location = loc
        d = ctr - Vector(loc); o.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
else:
    sc.render.engine = "BLENDER_WORKBENCH"
    sh = sc.display.shading; sh.light = "STUDIO"; sh.color_type = "TEXTURE"; sh.show_cavity = False
    sc.world = bpy.data.worlds.new("w"); sc.world.color = (0.1, 0.1, 0.12)
cam = bpy.data.cameras.new("c"); co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
cam.type = "ORTHO"
if a.zoom == "head":
    top = mx.z; cz = top - 0.11; cam.ortho_scale = 0.40
elif a.zoom == "upper":
    cz = mx.z - 0.42; cam.ortho_scale = 1.0
else:
    cz = ctr.z; cam.ortho_scale = H * 1.18 * (1.25 if False else 1)
    cam.ortho_scale = max(H * 1.25 * (a.res / (a.res * 1.25)), 0.1) * 1.0
    cam.ortho_scale = H * 1.12 * 1.25 / 1.25 * 1.0
    cam.ortho_scale = H * 1.12
imgs = []
tmp = a.out + ".tmp"
for i, v in enumerate(a.views.split(",")):
    ang = {"front": 0, "q": 40, "side": 90, "back": 180, "q2": -40}[v]
    r = 6.0
    co.location = (ctr.x + r * math.sin(math.radians(ang)), ctr.y - r * math.cos(math.radians(ang)), cz)
    d = Vector((ctr.x, ctr.y, cz)) - co.location
    co.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = f"{tmp}_{i}.png"
    bpy.ops.render.render(write_still=True)
    imgs.append(sc.render.filepath)
from PIL import Image
ims = [Image.open(p) for p in imgs]
W = sum(i.width for i in ims); Hh = ims[0].height
out = Image.new("RGB", (W, Hh))
x = 0
for im in ims:
    out.paste(im.convert("RGB"), (x, 0)); x += im.width
out.save(a.out)
for p in imgs: os.remove(p)
print("ok", a.out, out.size)
