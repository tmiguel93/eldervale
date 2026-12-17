"""Retarget de clipes KayKit (CC0) para o esqueleto MakeHuman 'game_engine' (bpy).

Metodo (proprio): por osso mapeado, rotacao-delta em espaco mundo D = W_pose_src * R_rest_src^-1,
aplicada a pose de repouso do alvo previamente alinhada (O = arco minimo que leva a direcao do osso
alvo a direcao do osso fonte). Assim a direcao absoluta de cada segmento e copiada (T-pose KayKit vs
A-pose MakeHuman) e a torcao vem do delta mundial. Translacao so no pelvis, escalada pela razao das
alturas do quadril.
"""
import json
import math
import os
import bpy
from mathutils import Matrix, Quaternion, Vector

# nome canonico -> (acao KayKit, loop)
CLIPS = {
    "idle": ("Idle", True),
    "walk": ("Walking_A", True),
    "run": ("Running_A", True),
    "attack1": ("1H_Melee_Attack_Slice_Diagonal", False),
    "attack2": ("2H_Melee_Attack_Chop", False),
    "attack3": ("1H_Melee_Attack_Stab", False),
    "cast": ("Spellcast_Shoot", False),
    "cast_raise": ("Spellcast_Raise", False),
    "cast_long": ("Spellcast_Long", False),
    "shoot": ("1H_Ranged_Shoot", False),
    "aim": ("2H_Ranged_Aiming", True),
    "hit": ("Hit_A", False),
    "death": ("Death_A", False),
    "dodge": ("Dodge_Forward", False),
    "block": ("Block", True),
    "strafe_left": ("Running_Strafe_Left", True),
    "strafe_right": ("Running_Strafe_Right", True),
    "walk_back": ("Walking_Backwards", True),
    "interact": ("Interact", False),
    "cheer": ("Cheer", False),
    "punch": ("Unarmed_Melee_Attack_Punch_A", False),
    "jump": ("Jump_Full_Short", False),
}

# osso alvo -> lista de (osso fonte) ; 2 fontes = slerp 50%
MAP = {
    "pelvis": ["hips"],
    "spine_01": ["spine"],
    "spine_02": ["spine", "chest"],
    "spine_03": ["chest"],
    "neck_01": ["chest", "head"],
    "head": ["head"],
    "upperarm_l": ["upperarm.l"], "lowerarm_l": ["lowerarm.l"], "hand_l": ["hand.l"],
    "upperarm_r": ["upperarm.r"], "lowerarm_r": ["lowerarm.r"], "hand_r": ["hand.r"],
    "thigh_l": ["upperleg.l"], "calf_l": ["lowerleg.l"], "foot_l": ["foot.l"], "ball_l": ["toes.l"],
    "thigh_r": ["upperleg.r"], "calf_r": ["lowerleg.r"], "foot_r": ["foot.r"], "ball_r": ["toes.r"],
}
PRIMARY = {"spine_02": "spine", "neck_01": "head"}


def rest3(obj, bone):
    return (obj.matrix_world @ bone.matrix_local).to_3x3()


def pose3(obj, pb):
    return (obj.matrix_world @ pb.matrix).to_3x3()


def bone_dir(obj, bone):
    m = obj.matrix_world.to_3x3()
    return (m @ (bone.tail_local - bone.head_local)).normalized()


def apply(tgt, src_glb, spec, clips=None):
    scene = bpy.context.scene
    scene.render.fps = 24
    before = set(bpy.data.objects.keys())
    bpy.ops.import_scene.gltf(filepath=src_glb)
    new = [bpy.data.objects[n] for n in bpy.data.objects.keys() if n not in before]
    src = next(o for o in new if o.type == "ARMATURE")
    clips = clips or CLIPS
    tbones = tgt.data.bones
    # mundo alvo
    order = []
    def walk(b):
        order.append(b.name)
        for c in b.children:
            walk(c)
    for b in tbones:
        if b.parent is None:
            walk(b)
    # O por osso mapeado
    O = {}
    for tn, sl in MAP.items():
        sn = PRIMARY.get(tn, sl[0])
        dt = bone_dir(tgt, tbones[tn])
        ds = bone_dir(src, src.data.bones[sn])
        O[tn] = dt.rotation_difference(ds).to_matrix()
    # sinal lateral de verificacao
    for tn, sn in (("upperarm_l", "upperarm.l"), ("thigh_l", "upperleg.l")):
        xt = (tgt.matrix_world @ tbones[tn].head_local).x
        xs = (src.matrix_world @ src.data.bones[sn].head_local).x
        assert xt * xs > 0, f"lado invertido em {tn}: {xt} vs {xs}"
    hip_t = (tgt.matrix_world @ tbones["pelvis"].head_local).z
    hip_s = (src.matrix_world @ src.data.bones["hips"].head_local).z
    scale = hip_t / hip_s
    print(f"  retarget: escala quadril {scale:.3f} (alvo {hip_t:.3f} m / fonte {hip_s:.3f} m)")
    Rt = {b.name: rest3(tgt, b) for b in tbones}
    Rs = {b.name: rest3(src, b) for b in src.data.bones}
    if tgt.animation_data is None:
        tgt.animation_data_create()
    for pb in tgt.pose.bones:
        pb.rotation_mode = "QUATERNION"
    manifest = {"fps": 24, "clips": {}}
    missing = [v[0] for v in clips.values() if v[0] not in bpy.data.actions]
    assert not missing, f"acoes ausentes: {missing}"
    for cname, (aname, loop) in clips.items():
        act_src = bpy.data.actions[aname]
        src.animation_data_create()
        src.animation_data.action = act_src
        f0, f1 = int(act_src.frame_range[0]), int(act_src.frame_range[1])
        if f1 <= f0:
            f1 = f0 + 1
        act = bpy.data.actions.new(cname)
        tgt.animation_data.action = act
        for f in range(f0, f1 + 1):
            scene.frame_set(f)
            bpy.context.view_layer.update()
            W = {}
            for bn in order:
                b = tbones[bn]
                par = b.parent
                pb = tgt.pose.bones[bn]
                if bn in MAP:
                    srcs = MAP[bn]
                    qs = []
                    for sn in srcs:
                        D = pose3(src, src.pose.bones[sn]) @ Rs[sn].inverted()
                        qs.append(D.to_quaternion())
                    q = qs[0] if len(qs) == 1 else qs[0].slerp(qs[1], 0.5)
                    Wb = q.to_matrix() @ O[bn] @ Rt[bn]
                else:
                    Wb = (W[par.name] @ Rt[par.name].inverted() @ Rt[bn]) if par else Rt[bn]
                W[bn] = Wb
                if par:
                    rel = Rt[par.name].inverted() @ Rt[bn]
                    basis = (W[par.name] @ rel).inverted() @ Wb
                else:
                    basis = Rt[bn].inverted() @ Wb
                qb = basis.to_quaternion()
                pb.rotation_quaternion = qb
                pb.keyframe_insert("rotation_quaternion", frame=f - f0)
            # translacao do pelvis
            hs = src.pose.bones["hips"].head
            hs_rest = src.data.bones["hips"].head_local
            d = (src.matrix_world.to_3x3() @ (hs - hs_rest)) * scale
            b = tbones["pelvis"]
            par = b.parent
            rel = Rt[par.name].inverted() @ Rt[b.name]
            pbp = tgt.pose.bones["pelvis"]
            pbp.location = (W[par.name] @ rel).inverted() @ d
            pbp.keyframe_insert("location", frame=f - f0)
        manifest["clips"][cname] = {"source": aname, "frames": f1 - f0 + 1, "loop": loop}
    # limpa fonte
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    for a in list(bpy.data.actions):
        if a.name not in clips:
            bpy.data.actions.remove(a)
    tgt.animation_data.action = bpy.data.actions.get("idle")
    scene.frame_set(0)
    bpy.context.view_layer.update()
    for a in bpy.data.actions:
        a.use_fake_user = True
    spec["_anim_manifest"] = manifest
