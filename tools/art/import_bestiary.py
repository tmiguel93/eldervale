"""Importa os monstros do Quaternius 'Bestiary - Dungeon Monsters Kit' (licenca QAL: NAO redistribuir, NAO versionar) e
adiciona os 22 clipes do pipeline (retarget KayKit, mesmo de retarget.py), gerando GLB animado LOCAL para placeholders
de brute/boss. Saida em assets/third_party/quaternius_bestiary/ (ja no .gitignore). So este script e versionado.

Uso (python do Blender/bpy 5.x):
  python tools/art/import_bestiary.py "<pasta com Imp.glb e Puglin.glb>" assets/third_party/quaternius_bestiary \
         --anim-src assets/third_party/kaykit_adventurers/Knight.glb
Extrair os GLB dos zips locais (tools/*.zip, ignorados pelo git): Bestiary...zip -> Exports/GLB (Godot-Unreal)/{Imp,Puglin}.glb
O esqueleto do Bestiary usa os mesmos nomes do Quaternius Outfits (UE: pelvis, spine_01.., Head...), entao o retarget funciona direto
(Head->head; juntas *_leaf permanecem; 55 juntas).
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import bpy
import export_glb

MONSTERS = {"Imp": "imp", "Puglin": "puglin"}


def run(src_dir, out_dir, anim_src):
    os.makedirs(out_dir, exist_ok=True)
    for fname, cid in MONSTERS.items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=os.path.join(src_dir, fname + ".glb"))
        for o in [o for o in bpy.data.objects if o.type == "MESH" and o.parent is None]:
            bpy.data.objects.remove(o, do_unlink=True)  # Icosphere auxiliar sem skin
        arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
        arm.name = "Armature"
        for ob in [o for o in bpy.data.objects if o.type == "MESH"]:
            if "Head" in ob.vertex_groups:
                ob.vertex_groups["Head"].name = "head"
        arm.data.bones["Head"].name = "head"
        spec = {"id": cid}
        # translacao do pelvis escalada pela razao de alturas; quadril do monstro != KayKit (retarget.py calcula)
        export_glb.run(arm, os.path.join(out_dir, cid + "_anim.glb"), spec, anim_src, image_format="AUTO")
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, cid + ".blend"))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src_dir")
    ap.add_argument("out_dir")
    ap.add_argument("--anim-src", required=True)
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    run(a.src_dir, a.out_dir, a.anim_src)
