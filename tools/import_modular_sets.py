#!/usr/bin/env python3
"""E9 - Fatia os "sets" modulares CC0 de um unico glTF/GLB grande (Loafbrr: Mines & Caves, Modular Dungeon Tiles) em pecas
avulsas .gltf+.bin em assets/third_party/<pacote>/, com texturas reduzidas (PNG) ao lado.

Uso (raiz do repo):
  python3 -I tools/import_modular_sets.py --mines <Modular_Mine_Set.glb> --mines-tex <pasta Textures> [--dungeon <ModularDungeonTiles.gltf>] [--dry]
Conteudo dos zips = dado nao confiavel: so se le JSON/binario e PNG (Pillow); nada e executado.
 - cada peca selecionada (no raiz do set) vira um glTF com a subarvore do no (sem malhas "-colonly"), translacao do raiz zerada
   (os sets vem dispostos em grade) e so os acessores/materiais usados;
 - Mines: os materiais do set vem SEM textura (so cor); ligamos as texturas 1k da pasta Textures (Diffuse/Normal/ARM-AR) aos 4 materiais,
   reduzidas a 1024 (cor/normal) e 512 (ARM);
 - Dungeon: as 9 imagens embutidas sao extraidas para textures/ (1024/512).
Depois: godot --headless --path . --import ; node tools/import_audit.mjs ; python3 tools/build_asset_manifest.py
"""
import argparse, base64, io, json, os, re, struct, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TP = os.path.join(ROOT, "assets", "third_party")
CT_SIZE = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}
TYPE_N = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT2": 4, "MAT3": 9, "MAT4": 16}

MINES = """Wall_Mines_A Wall_Mines_B Wall_Mines_C Wall_Mines_D Wall_Mines_Tunnel_Low Wall_Mines_Tunnel_Mid Wall_Mines_Tunnel_High
Wall_Mines_Entrance_A Wall_Mines_Entrance_B Wall_Mines_Corner Wall_Caves_A Wall_Caves_B Wall_Caves_C Wall_Caves_D Wall_Caves_Entrance_A
Wall_Caves_Entrance_B Wall_Caves_Corner Ground_Cave_A Ground_Cave_B Ground_Cave_C Ground_Mines_A Ground_Mines_B Ground_Mines_C Ground_Mines_D
Ground_Mound_A Ground_Mound_B Cave_Rocks_A Cave_Rocks_B Cave_Rocks_C Cave_Rocks_D Cave_Pillar_A Cave_Pillar_B Cave_Pillar_C
Tunnel_A Tunnel_B Tunnel_Corner_A Tunnel_Corner_B Panel_Wood_A Panel_Wood_B Panel_Wood_Entrance_A Beam_A Beam_B Post_A Post_B Post_C
Post_Reinforced_A Post_Reinforced_B Rail_A Rail_B Rail_C Rail_End Rails_Corner_90Deg_A Ladder_Short Ladder_Tall Mine_Cart_AB_grp Mine_Cart_BB_grp
Wood_Platform_A Wood_Platform_Planks_A Wood_Platform_Stairs_A Wood_Platform_Post_A Cave_Platform_A Cave_Platform_B""".split()

DUNGEON = """Wall_Wall_A Wall_Entrance_B_A Wall_Entrance_C_A Wall_Window_A_A Wall_Window_B_A Wall_Wall_Broken_A Pillar_A_1 Pillar_B_2 Pillar_C_1
Pillar_D_1 Pillar_Double_A_1 Pillar_Quad_A Platform_A Platform_Half_1 Platform_Stairs_B_1 Decor_FloorBricks_1 Decor_FloorBricks_2 Decor_FloorBricks_3
Decor_WallPanel_1 Decor_WallPanel_Entrance_1 Decor_WallPanel_Window_1""".split()

MINE_MATS = {  # material -> (pasta, difusa, normal, arm)
    "Mine_Carts": ("MineCarts", "Mine_Carts_1k_Diffuse.png", "Mine_Carts_1k_Normal.png", "Mine_Carts_1k_ARM.png"),
    "MinesTrim": ("MineTrim", "MineTrim_1k_Diffuse.png", "MineTrim_1k_Normal.png", "MineTrim_1k_ARM.png"),
    "Mines_Ground": ("MinesGround", "Mines_Ground_1k_Diffuse.png", "Mines_Ground_1k_Normal.png", "Mines_Ground_1k_AR.png"),
    "Mines_Walls": ("MineWalls", "Mine_Walls_1k_Diffuse.png", "Mine_Walls_1k_Normal.png", "Mine_Walls_1k_ARM.png"),
}


def load(path):
    with open(path, "rb") as f: d = f.read()
    if d[:4] == b"glTF":
        jl = struct.unpack("<I", d[12:16])[0]
        js = json.loads(d[20:20 + jl]); off = 20 + jl
        bl = struct.unpack("<I", d[off:off + 4])[0]
        return js, d[off + 8:off + 8 + bl]
    js = json.loads(d)
    uri = js["buffers"][0]["uri"]
    assert uri.startswith("data:"), "buffer externo nao suportado"
    return js, base64.b64decode(uri.split(",", 1)[1])


def acc_bytes(js, bin_, ai):
    a = js["accessors"][ai]
    assert "sparse" not in a, "acessor sparse nao suportado"
    bv = js["bufferViews"][a["bufferView"]]
    esz = CT_SIZE[a["componentType"]] * TYPE_N[a["type"]]
    stride = bv.get("byteStride", esz)
    base = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    if stride == esz:
        return bin_[base:base + esz * a["count"]]
    return b"".join(bin_[base + i * stride: base + i * stride + esz] for i in range(a["count"]))


def collect(js, ni, skip=("colonly",)):
    n = js["nodes"][ni]
    if any(s in n.get("name", "") for s in skip): return []
    out = [ni]
    for c in n.get("children", []): out += collect(js, c, skip)
    return out


def extract(js, bin_, root, matmap, name):
    """Devolve (gltf_dict, bin_bytes) da subarvore de `root`. matmap(material_index) -> dict novo."""
    nodes = collect(js, root)
    remap = {ni: i for i, ni in enumerate(nodes)}
    new = {"asset": {"version": "2.0", "generator": "tools/import_modular_sets.py"}, "scene": 0, "scenes": [{"nodes": [0]}],
           "nodes": [], "meshes": [], "materials": [], "accessors": [], "bufferViews": [], "buffers": []}
    data = bytearray(); macc = {}; mmesh = {}; mmat = {}
    def add_acc(ai):
        if ai in macc: return macc[ai]
        a = dict(js["accessors"][ai]); raw = acc_bytes(js, bin_, ai)
        while len(data) % 4: data.append(0)
        new["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": len(raw)} | ({"target": 34963} if a["type"] == "SCALAR" and a["componentType"] in (5123, 5125) else {"target": 34962}))
        data.extend(raw)
        a.pop("bufferView", None); a.pop("byteOffset", None); a["bufferView"] = len(new["bufferViews"]) - 1
        new["accessors"].append(a); macc[ai] = len(new["accessors"]) - 1
        return macc[ai]
    for ni in nodes:
        n = dict(js["nodes"][ni]); n["name"] = n.get("name", "n") if ni != root else name
        if ni == root: n.pop("translation", None)
        if "children" in n: n["children"] = [remap[c] for c in n["children"] if c in remap]
        if not n.get("children"): n.pop("children", None)
        if "mesh" in n:
            mi = n["mesh"]
            if mi not in mmesh:
                m = json.loads(json.dumps(js["meshes"][mi]))
                for p in m["primitives"]:
                    p["attributes"] = {k: add_acc(v) for k, v in p["attributes"].items() if k in ("POSITION", "NORMAL", "TEXCOORD_0", "TANGENT")}
                    if "indices" in p: p["indices"] = add_acc(p["indices"])
                    mat = p.get("material")
                    if mat is not None:
                        if mat not in mmat:
                            new["materials"].append(matmap(mat)); mmat[mat] = len(new["materials"]) - 1
                        p["material"] = mmat[mat]
                new["meshes"].append(m); mmesh[mi] = len(new["meshes"]) - 1
            n["mesh"] = mmesh[mi]
        n.pop("extras", None)
        new["nodes"].append(n)
    new["buffers"] = [{"byteLength": len(data), "uri": name + ".bin"}]
    return new, bytes(data)


def save_tex(img, path, lim):
    if max(img.size) > lim: img = img.resize((lim, lim), Image.LANCZOS)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, optimize=True)


def write_piece(out, name, g, b, dry):
    if dry: return
    with open(os.path.join(out, name + ".gltf"), "w", encoding="utf-8", newline="\n") as f: json.dump(g, f, separators=(",", ":"))
    with open(os.path.join(out, name + ".bin"), "wb") as f: f.write(b)


def do_mines(path, texdir, dry):
    js, bin_ = load(path)
    out = os.path.join(TP, "loafbrr_mines_caves"); os.makedirs(out, exist_ok=True) if not dry else None
    by_name = {n["name"]: i for i, n in enumerate(js["nodes"]) if n.get("name")}
    for mname, (d, dif, nor, arm) in MINE_MATS.items():
        if not dry:
            for src, lim in ((dif, 1024), (nor, 1024), (arm, 512)):
                save_tex(Image.open(os.path.join(texdir, d, src)).convert("RGB"), os.path.join(out, "textures", src.replace("_1k", "")), lim)
    def matmap(mi):
        m = js["materials"][mi]; mname = m["name"]; d, dif, nor, arm = MINE_MATS[mname]
        t = lambda s: "textures/" + s.replace("_1k", "")
        return {"name": mname, "doubleSided": True, "_img": [t(dif), t(nor), t(arm)]}
    n = 0; miss = []
    for name in MINES:
        if name not in by_name: miss.append(name); continue
        g, b = extract(js, bin_, by_name[name], matmap, name)
        finalize_images(g)
        write_piece(out, name, g, b, dry); n += 1
    lic(out, "Mines & Caves modular set - Loafbrr (https://loafbrr.itch.io/), CC0 1.0 (README.txt do set: 'LICENSE: Creative Commons 0/ CC0'). Pecas fatiadas do Modular_Mine_Set.glb por tools/import_modular_sets.py (texturas 1k ligadas aos materiais; reduzidas a 1024/512).", dry)
    print("loafbrr_mines_caves pecas:", n, "faltando:", miss)


def finalize_images(g):
    """Converte o marcador `_img` dos materiais (difusa, normal, arm) em images/textures/pbr do glTF."""
    g["images"] = []; g["textures"] = []; g["samplers"] = [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]
    for m in g["materials"]:
        im = m.pop("_img", None)
        if not im: continue
        ids = []
        for u in im:
            g["images"].append({"uri": u}); g["textures"].append({"sampler": 0, "source": len(g["images"]) - 1}); ids.append(len(g["textures"]) - 1)
        m["pbrMetallicRoughness"] = {"baseColorTexture": {"index": ids[0]}, "metallicRoughnessTexture": {"index": ids[2]}, "metallicFactor": 1.0, "roughnessFactor": 1.0}
        m["normalTexture"] = {"index": ids[1]}
    if not g["images"]:
        for k in ("images", "textures", "samplers"): g.pop(k)


def do_dungeon(path, dry):
    js, bin_ = load(path)
    out = os.path.join(TP, "loafbrr_dungeon_tiles"); os.makedirs(out, exist_ok=True) if not dry else None
    imgs = {}
    for i, im in enumerate(js["images"]):
        bv = js["bufferViews"][im["bufferView"]]
        raw = bin_[bv.get("byteOffset", 0): bv.get("byteOffset", 0) + bv["byteLength"]]
        nm = re.sub(r"[^A-Za-z0-9]+", "_", im["name"]).strip("_") + ".png"
        low = nm.lower(); lim = 1024 if ("normal" in low or "base" in low) else 512
        if not dry:
            img = Image.open(io.BytesIO(raw)).convert("RGB")
            if "base" in low:
                # a cor base do set e laranja vivo (feita para ser tingida): puxamos para pedra cinza-quente e escura (documentado em ASSET_CREDITS)
                h, sat, val = img.convert("HSV").split()
                img = Image.merge("HSV", (h, sat.point(lambda x: int(x * 0.2)), val.point(lambda x: int(x * 0.72)))).convert("RGB")
            save_tex(img, os.path.join(out, "textures", nm), lim)
        imgs[i] = "textures/" + nm
    tex_src = {i: t["source"] for i, t in enumerate(js["textures"])}
    def conv_tex(ti): return imgs[tex_src[ti]]
    def matmap(mi):
        m = json.loads(json.dumps(js["materials"][mi])); new = {"name": m["name"], "doubleSided": True}
        pbr = m.get("pbrMetallicRoughness", {})
        if "baseColorTexture" in pbr:
            new["_tex"] = {"base": conv_tex(pbr["baseColorTexture"]["index"]), "rough": conv_tex(pbr["metallicRoughnessTexture"]["index"]) if "metallicRoughnessTexture" in pbr else None,
                           "normal": conv_tex(m["normalTexture"]["index"]) if "normalTexture" in m else None}
        else:
            new["pbrMetallicRoughness"] = pbr
        return new
    by_name = {n["name"]: i for i, n in enumerate(js["nodes"]) if n.get("name")}
    n = 0; miss = []
    for name in DUNGEON:
        if name not in by_name: miss.append(name); continue
        g, b = extract(js, bin_, by_name[name], matmap, name)
        g["images"] = []; g["textures"] = []; g["samplers"] = [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]
        for m in g["materials"]:
            t = m.pop("_tex", None)
            if not t: continue
            def addt(u):
                g["images"].append({"uri": u}); g["textures"].append({"sampler": 0, "source": len(g["images"]) - 1}); return len(g["textures"]) - 1
            pbr = {"baseColorTexture": {"index": addt(t["base"])}, "metallicFactor": 0.0, "roughnessFactor": 1.0}
            if t["rough"]: pbr["metallicRoughnessTexture"] = {"index": addt(t["rough"])}
            m["pbrMetallicRoughness"] = pbr
            if t["normal"]: m["normalTexture"] = {"index": addt(t["normal"])}
        if not g["images"]:
            for k in ("images", "textures", "samplers"): g.pop(k)
        write_piece(out, name, g, b, dry); n += 1
    lic(out, "Modular Dungeon Tiles - Loafbrr (https://loafbrr.itch.io/), CC0 1.0 (README.txt do set: 'LICENSE: Creative Commons 0/ CC0'). Pecas fatiadas de ModularDungeonTiles.gltf por tools/import_modular_sets.py (texturas extraidas e reduzidas a 1024/512; cor base dessaturada e escurecida: de laranja vivo para pedra cinza-quente).", dry)
    print("loafbrr_dungeon_tiles pecas:", n, "faltando:", miss)


def lic(out, text, dry):
    if dry: return
    with open(os.path.join(out, "LICENSE.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(text + "\nLicense text: https://creativecommons.org/publicdomain/zero/1.0/\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--mines"); ap.add_argument("--mines-tex"); ap.add_argument("--dungeon"); ap.add_argument("--dry", action="store_true")
    a = ap.parse_args()
    if a.mines: do_mines(a.mines, a.mines_tex, a.dry)
    if a.dungeon: do_dungeon(a.dungeon, a.dry)

main()
