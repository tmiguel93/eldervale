import bpy, os


def run(arm_obj, path, spec, anim_src, image_format="AUTO", manifest=True):
    if anim_src:
        import retarget
        retarget.apply(arm_obj, anim_src, spec)
    bpy.ops.object.select_all(action="SELECT")
    kw = dict(filepath=path, export_format="GLB", export_skins=True, export_apply=False,
              export_image_format=image_format, export_yup=True, export_texcoords=True, export_normals=True,
              export_materials="EXPORT", export_animations=bool(anim_src), use_selection=True)
    if image_format == "JPEG":
        kw["export_jpeg_quality"] = 88
    if anim_src:
        kw.update(export_animation_mode="ACTIONS", export_force_sampling=True, export_optimize_animation_size=True,
                  export_anim_single_armature=True, export_reset_pose_bones=True)
    bpy.ops.export_scene.gltf(**kw)
    if manifest and spec.get("_anim_manifest"):
        import json
        json.dump(spec["_anim_manifest"], open(path[:-4] + ".anim.json", "w"), indent=1)
    print("GLB:", path, os.path.getsize(path) // 1024, "KB")
