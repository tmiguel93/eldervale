#!/usr/bin/env python3
"""E9 - Importa subconjuntos dos kits CC0 (Quaternius MegaKits [Standard]) para assets/third_party/.

Uso (raiz do repo):  python3 -I tools/import_scenery_packs.py --village <dir glTF> --props <dir glTF> [--dry]
 - copia so os .gltf/.bin escolhidos (listas abaixo), reescreve `images[].uri` para `textures/<arq>` e grava as texturas
   (so as referenciadas) reduzidas: BaseColor/Normal -> 1024 px, ORM/Roughness/Metal -> 512 px (PNG otimizado);
 - grava LICENSE.txt (CC0 + fonte) ao lado. Os zips ficam em tools/ (gitignorados por *.zip); o conteudo e tratado como dado
   nao confiavel: so se le JSON e PNG (Pillow), nada e executado.
Depois: godot --headless --path . --import ; node tools/import_audit.mjs --fix ; python3 tools/build_asset_manifest.py
"""
import argparse, json, os, shutil, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TP = os.path.join(ROOT, "assets", "third_party")

VILLAGE = """Wall_Plaster_Straight Wall_Plaster_Straight_Base Wall_Plaster_Door_Flat Wall_Plaster_Door_Round Wall_Plaster_Window_Wide_Flat
Wall_Plaster_Window_Thin_Round Wall_Plaster_WoodGrid Wall_UnevenBrick_Straight Wall_UnevenBrick_Door_Round Wall_UnevenBrick_Window_Wide_Round
Wall_UnevenBrick_Window_Thin_Round Wall_Arch Corner_Exterior_Wood Corner_ExteriorWide_Wood Door_1_Flat Door_2_Round Window_Wide_Flat1
Window_Thin_Round1 WindowShutters_Wide_Flat_Open WindowShutters_Thin_Round_Closed Roof_RoundTiles_4x4 Roof_RoundTiles_6x4 Roof_RoundTiles_6x6
Roof_RoundTiles_6x8 Roof_RoundTiles_8x8 Roof_RoundTiles_6x10 Roof_Front_Brick4 Roof_Front_Brick6 Roof_Front_Brick8 Roof_Wooden_2x1 Roof_Log
Prop_Chimney Prop_Chimney2 Floor_WoodDark Floor_UnevenBrick Floor_Brick Prop_Wagon Prop_WoodenFence_Single Prop_WoodenFence_Extension1
Prop_WoodenFence_Extension2 Prop_Crate Prop_Support Prop_Vine1 Prop_Vine2 Prop_Brick1 Prop_Brick2 Prop_ExteriorBorder_Straight1
Prop_ExteriorBorder_Straight2 Prop_ExteriorBorder_Corner Stairs_Exterior_Straight Stairs_Exterior_NoFirstStep Balcony_Simple_Straight""".split()

PROPS = """Barrel Barrel_Apples Barrel_Holder Bench Chest_Wood Crate_Wooden Crate_Metal Table_Large Stall_Cart_Empty Stall_Empty Torch_Metal
Candle_1 CandleStick_Triple Banner_1 Banner_2 Anvil Anvil_Log Workbench Dummy Cauldron Chair_1 Stool Lantern_Wall Bucket_Wooden_1 Bucket_Metal
FarmCrate_Apple FarmCrate_Empty WeaponStand Bed_Twin1 Shelf_Arch Bookcase_2 Cabinet Mug Coin_Pile Rope_1 Pot_1 Bag Pouch_Large Cage_Small
Vase_2 Vase_4 Chalice Peg_Rack Shield_Wooden Table_Plate Potion_1 Potion_2 Scroll_1 BookStand Book_Stack_1 Chain_Coil Whetstone Sword_Bronze
Axe_Bronze Pickaxe_Bronze Table_Fork Chandelier""".split()

PACKS = {
    "quaternius_village_megakit": {"names": VILLAGE, "lic": "Medieval Village MegaKit [Standard] - Quaternius (https://quaternius.com), CC0 1.0 Universal (public domain). Subset converted by tools/import_scenery_packs.py (textures reduced to 1024/512 px; glTF image uris rewritten)."},
    "quaternius_fantasy_props_megakit": {"names": PROPS, "lic": "Fantasy Props MegaKit [Standard] - Quaternius (https://quaternius.com), CC0 1.0 Universal (public domain). Subset converted by tools/import_scenery_packs.py (textures reduced to 1024/512 px; glTF image uris rewritten)."},
}

def tex_limit(name):
    n = name.lower()
    return 1024 if ("basecolor" in n or "normal" in n) else 512

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--village"); ap.add_argument("--props"); ap.add_argument("--dry", action="store_true")
    a = ap.parse_args()
    src = {"quaternius_village_megakit": a.village, "quaternius_fantasy_props_megakit": a.props}
    total = 0
    for pkg, cfg in PACKS.items():
        sdir = src[pkg]
        if not sdir: continue
        out = os.path.join(TP, pkg); tdir = os.path.join(out, "textures")
        used_tex = set(); n = 0; missing = []
        if not a.dry: os.makedirs(tdir, exist_ok=True)
        for name in cfg["names"]:
            gp = os.path.join(sdir, name + ".gltf")
            if not os.path.exists(gp): missing.append(name); continue
            with open(gp, encoding="utf-8") as f: g = json.load(f)
            for im in g.get("images", []):
                u = os.path.basename(im["uri"]); used_tex.add(u); im["uri"] = "textures/" + u
            for b in g["buffers"]:
                b["uri"] = os.path.basename(b["uri"])
            if not a.dry:
                with open(os.path.join(out, name + ".gltf"), "w", encoding="utf-8", newline="\n") as f: json.dump(g, f, separators=(",", ":"))
                shutil.copyfile(os.path.join(sdir, g["buffers"][0]["uri"]), os.path.join(out, g["buffers"][0]["uri"]))
            n += 1
        for t in sorted(used_tex):
            sp = os.path.join(sdir, t)
            if not os.path.exists(sp):
                missing.append("tex:" + t); continue
            if a.dry: continue
            im = Image.open(sp); lim = tex_limit(t)
            if max(im.size) > lim: im = im.resize((lim, lim), Image.LANCZOS)
            im.save(os.path.join(tdir, t), optimize=True)
        if not a.dry:
            with open(os.path.join(out, "LICENSE.txt"), "w", encoding="utf-8", newline="\n") as f:
                f.write(cfg["lic"] + "\nLicense text: https://creativecommons.org/publicdomain/zero/1.0/\n")
        print(pkg, "modelos:", n, "texturas:", len(used_tex), "faltando:", missing)
        total += n
    print("OK", total)

main()
