extends RefCounted
## E9: kits CC0 de cenario (Quaternius Medieval Village + Fantasy Props, Loafbrr Mines & Caves + Dungeon Tiles) integrados via
## SceneryStructures / SceneryLayers. Verifica catalogo (data/art/scenery/packs.json), arquivos, LOD/shadow mesh, camada deterministica,
## regra de camera, plano base intacto, vilarejo de Greenwood e que nada local-only e referenciado.

const H = preload("res://tests/e8_scenery/e8s_helpers.gd")
const CATALOG: String = "res://data/art/scenery/packs.json"


func run(ctx: Variant) -> void:
	_catalog(ctx)
	_files(ctx)
	_structures(ctx)
	_layer_plan(ctx)
	_village(ctx)
	_camera_rule(ctx)
	_base_plan_intact(ctx)
	_export_and_local_only(ctx)


func _catalog_doc() -> Dictionary:
	var f: FileAccess = FileAccess.open(CATALOG, FileAccess.READ)
	if f == null:
		return {}
	var d: Variant = JSON.parse_string(f.get_as_text())
	return d as Dictionary if typeof(d) == TYPE_DICTIONARY else {}


func _catalog(ctx: Variant) -> void:
	var doc: Dictionary = _catalog_doc()
	ctx.check(not doc.is_empty(), "packs.json legivel")
	var packs: Array = doc.get("packs", [])
	ctx.check(packs.size() == 4, "4 pacotes CC0 catalogados (%d)" % packs.size())
	var ids: PackedStringArray = PackedStringArray()
	for p: Dictionary in packs:
		ids.append(String(p["id"]))
		ctx.check(String(p["license"]) == "CC0-1.0", "%s: licenca CC0-1.0" % p["id"])
		ctx.check(FileAccess.file_exists("res://assets/third_party/%s/LICENSE.txt" % p["id"]), "%s: LICENSE.txt ao lado dos modelos" % p["id"])
		for sid: Variant in p["structures"]:
			ctx.check(SceneryStructures.catalog().has(String(sid)), "%s: estrutura '%s' existe no catalogo" % [p["id"], sid])
	for pk: String in SceneryLayers.all_packages():
		ctx.check(ids.has(pk), "pacote da camada esta no catalogo: " + pk)
	ctx.check((doc.get("local_only", []) as Array).size() >= 10, "pacotes local-only listados com motivo")
	for lo: Dictionary in doc.get("local_only", []):
		ctx.check(not String(lo.get("reason", "")).is_empty(), "local-only com motivo: " + String(lo.get("name", "?")))


func _files(ctx: Variant) -> void:
	var mf: Dictionary = (JSON.parse_string(FileAccess.get_file_as_string("res://assets/ASSET_MANIFEST.json")) as Dictionary)
	var by_pkg: Dictionary = {}
	for k: Variant in (mf["assets"] as Dictionary):
		var a: Dictionary = (mf["assets"] as Dictionary)[k]
		if a["category"] == "model":
			by_pkg[a["package"]] = int(by_pkg.get(a["package"], 0)) + 1
	var total_mb: float = 0.0
	var bad_tex: int = 0
	var textures: int = 0
	var lod_bad: int = 0
	var models: int = 0
	for p: Dictionary in _catalog_doc().get("packs", []):
		var pkg: String = String(p["id"])
		ctx.check(int(by_pkg.get(pkg, 0)) == int(p["models"]), "%s: manifest tem %d modelos (catalogo %d)" % [pkg, int(by_pkg.get(pkg, 0)), int(p["models"])])
		ctx.check(String((mf["packages"] as Dictionary).get(pkg, {}).get("license", "")) == "CC0-1.0", "%s: licenca CC0-1.0 no manifest" % pkg)
		var dir: String = "res://assets/third_party/%s/" % pkg
		for f: String in _walk(dir):
			total_mb += float(FileAccess.get_file_as_bytes(f).size()) / 1048576.0
			if f.ends_with(".png"):
				textures += 1
				var head: PackedByteArray = FileAccess.get_file_as_bytes(f).slice(0, 24)
				var w: int = (head[16] << 24) | (head[17] << 16) | (head[18] << 8) | head[19]
				var h: int = (head[20] << 24) | (head[21] << 16) | (head[22] << 8) | head[23]
				if maxi(w, h) > 1024:
					bad_tex += 1
			elif f.ends_with(".gltf"):
				models += 1
				var imp: String = FileAccess.get_file_as_string(f + ".import")
				if not (imp.contains("meshes/generate_lods=true") and imp.contains("meshes/create_shadow_meshes=true")):
					lod_bad += 1
	ctx.check(models == 192, "192 modelos importados (%d)" % models)
	ctx.check(textures >= 40, "texturas PNG dos kits (%d)" % textures)
	ctx.check(bad_tex == 0, "nenhuma textura acima de 1024 px")
	ctx.check(lod_bad == 0, "todo modelo tem LOD + shadow mesh no .import (%d sem)" % lod_bad)
	ctx.check(total_mb < 60.0, "orcamento comitado dos kits < 60 MB (%.1f MB)" % total_mb)


func _walk(dir: String) -> PackedStringArray:
	var out: PackedStringArray = PackedStringArray()
	var d: DirAccess = DirAccess.open(dir)
	if d == null:
		return out
	for f: String in d.get_files():
		if not f.ends_with(".import"):
			out.append(dir + f)
	for sub: String in d.get_directories():
		out.append_array(_walk(dir + sub + "/"))
	return out


func _structures(ctx: Variant) -> void:
	ModelRig.force_enabled = 1
	SceneryBuilder.clear_cache()
	var missing: int = 0
	var empty: int = 0
	var all: PackedStringArray = SceneryLayers.all_assets()
	ctx.check(all.size() > 90, "camada + vitrines citam muitos assets (%d)" % all.size())
	for path: String in all:
		if not ResourceLoader.exists(path):
			missing += 1
			print("   ausente: ", path)
			continue
		var info: Dictionary = SceneryBuilder.asset_info(path)
		if not bool(info["ok"]):
			empty += 1
			print("   sem malha: ", path)
	ctx.check(missing == 0, "todo asset da camada existe")
	ctx.check(empty == 0, "todo asset da camada tem malha")
	# pecas modulares: casa montada tem a altura esperada (paredes 3,12 m + telhado) e pivo nativo (base em y=0)
	var wall: Dictionary = SceneryBuilder.asset_info(SceneryStructures.v("Wall_Plaster_Straight"))
	ctx.check(is_equal_approx((wall["aabb"] as AABB).size.x, 2.0), "modulo de parede tem 2 m")
	ctx.check(absf((wall["aabb"] as AABB).position.y) < 0.05, "parede tem a base em y=0 (pivo nativo)")
	for sid: String in SceneryStructures.ids():
		var def: Dictionary = SceneryStructures.catalog()[sid]
		ctx.check((def["parts"] as Array).size() >= 4, "%s: estrutura tem pecas (%d)" % [sid, (def["parts"] as Array).size()])
		ctx.check(float(def["radius"]) > 1.0 and float(def["height"]) > 0.5, "%s: raio e altura validos" % sid)
	var house: Array = SceneryStructures.parts_for("house_medium")
	var roofs: int = 0
	var doors: int = 0
	for pt: Dictionary in house:
		var n: String = String(pt["asset"]).get_file()
		roofs += 1 if n.begins_with("Roof_RoundTiles") else 0
		doors += 1 if n.begins_with("Wall_Plaster_Door") else 0
	ctx.check(roofs == 1 and doors == 1, "casa media: 1 telhado e 1 porta")
	ModelRig.force_enabled = -1
	SceneryBuilder.clear_cache()


func _layer_plan(ctx: Variant) -> void:
	for zid: String in SceneryLayers.zone_ids():
		var z: ZoneDef = H.zone(zid)
		var th: Dictionary = SceneryTheme.for_zone(zid)
		var a: Array[Dictionary] = SceneryPlan.build_layered(z, th, 1.0)
		var b: Array[Dictionary] = SceneryPlan.build_layered(z, th, 1.0)
		ctx.check(a.size() == b.size() and SceneryPlan.digest(a) == SceneryPlan.digest(b), "%s: plano com camada e deterministico" % zid)
		var low: Array[Dictionary] = SceneryPlan.build_layered(z, th, 0.35)
		var med: Array[Dictionary] = SceneryPlan.build_layered(z, th, 0.7)
		ctx.check(low.size() <= med.size() and med.size() <= a.size(), "%s: densidade cresce com a camada (%d/%d/%d)" % [zid, low.size(), med.size(), a.size()])
		var keys: Dictionary = {}
		for p: Dictionary in a:
			keys["%s|%.3f|%.3f|%s" % [p["rule"], (p["pos"] as Vector3).x, (p["pos"] as Vector3).z, String(p["asset"]).get_file()]] = true
		var nested: bool = true
		for p2: Dictionary in low:
			nested = nested and keys.has("%s|%.3f|%.3f|%s" % [p2["rule"], (p2["pos"] as Vector3).x, (p2["pos"] as Vector3).z, String(p2["asset"]).get_file()])
		ctx.check(nested, "%s: Baixa e subconjunto de Alta (com camada)" % zid)
		var ex: Dictionary = SceneryPlan.exclusions(z, th)
		var bad: int = 0
		var nan: int = 0
		for p3: Dictionary in a:
			var v: Vector3 = p3["pos"]
			if not (is_finite(v.x) and is_finite(v.y) and is_finite(v.z)):
				nan += 1
			if String(p3["kind"]) == "scatter" and String(p3["rule"]).begins_with("p_"):
				for r: Rect2 in ex["rects"]:
					if r.has_point(Vector2(v.x, v.z)):
						bad += 1
		ctx.check(nan == 0, "%s: posicoes finitas (camada)" % zid)
		ctx.check(bad == 0, "%s: props da camada fora de colisores" % zid)
		var kinds: Dictionary = {}
		for p4: Dictionary in a:
			kinds[p4["kind"]] = int(kinds.get(p4["kind"], 0)) + 1
			if p4["kind"] == "structure":
				ctx.check(bool(p4["keep_origin"]) and float(p4["scale"]) > 0.0, "peca de estrutura mantem pivo e escala nativos")
				break
		print("   %s: %d colocacoes, tipos %s" % [zid, a.size(), str(kinds)])
	# vitrines: compoem, sem zona
	for sid: String in SceneryLayers.showcase_ids():
		var sc: Dictionary = SceneryLayers.showcase(sid)
		ctx.check((sc["structures"] as Array).size() >= 2, "vitrine '%s' tem estruturas" % sid)
		for s: Dictionary in sc["structures"]:
			ctx.check(SceneryStructures.catalog().has(String(s["id"])), "vitrine '%s': estrutura %s existe" % [sid, s["id"]])
	ctx.check(SceneryLayers.showcase("nao_existe").is_empty(), "vitrine desconhecida devolve vazio")
	ctx.check(SceneryLayers.for_zone("zone_inexistente").is_empty(), "zona sem camada devolve vazio")


func _village(ctx: Variant) -> void:
	var z: ZoneDef = H.zone("zone_hub")
	var layer: Dictionary = SceneryLayers.for_zone("zone_hub")
	var placed: Array[Dictionary] = SceneryPlan.layer_structures(z, layer, 1.0)
	var count: Dictionary = {}
	for s: Dictionary in placed:
		var k: String = String(s["id"]).split("_")[0]
		count[k] = int(count.get(k, 0)) + 1
	ctx.check(int(count.get("house", 0)) >= 14, "vilarejo: >= 14 casas (%d)" % int(count.get("house", 0)))
	ctx.check(int(count.get("stall", 0)) >= 5, "vilarejo: >= 5 barracas de mercado (%d)" % int(count.get("stall", 0)))
	ctx.check(int(count.get("camp", 0)) >= 1 and int(count.get("smithy", 0)) >= 1 and int(count.get("farm", 0)) >= 1, "vilarejo: acampamento, ferraria e fazenda")
	ctx.check(int(count.get("street", 0)) == 2, "vilarejo: 2 ruas calcadas")
	var plan: Array[Dictionary] = SceneryPlan.build_layered(z, SceneryTheme.for_zone("zone_hub"), 1.0)
	var old_backdrop: int = 0
	var structure_parts: int = 0
	for p: Dictionary in plan:
		old_backdrop += 1 if String(p["rule"]) == "backdrop_houses" else 0
		structure_parts += 1 if String(p["kind"]) == "structure" else 0
	ctx.check(old_backdrop == 0, "casas de fundo antigas substituidas pelo vilarejo")
	ctx.check(structure_parts > 500, "pecas do vilarejo no plano (%d)" % structure_parts)
	# nenhuma arvore/rocha do plano base dentro da pegada de uma casa
	var overlap: int = 0
	for p2: Dictionary in plan:
		if String(p2["kind"]) != "scatter" or String(p2["rule"]).begins_with("p_"):
			continue
		var pp: Vector3 = p2["pos"]
		for s2: Dictionary in placed:
			if (s2["flat_half"] as Vector2) == Vector2.ZERO and String(s2["id"]).begins_with("house") and Vector2(pp.x, pp.z).distance_to(Vector2((s2["pos"] as Vector3).x, (s2["pos"] as Vector3).z)) < float(s2["radius"]) - 0.5:
				overlap += 1
	ctx.check(overlap == 0, "scatter base nao atravessa casas (%d)" % overlap)
	var wild: Array[Dictionary] = SceneryPlan.layer_structures(H.zone("zone_wild"), SceneryLayers.for_zone("zone_wild"), 1.0)
	ctx.check(wild.size() >= 2, "mata: acampamento e carroca (%d)" % wild.size())


func _camera_rule(ctx: Variant) -> void:
	for zid: String in SceneryLayers.zone_ids():
		var z: ZoneDef = H.zone(zid)
		var rep: Dictionary = SceneryPlan.layer_report(z, SceneryLayers.for_zone(zid), 1.0)
		ctx.check((rep["rejected"] as Array).is_empty(), "%s: nenhuma estrutura alta ocluiria o jogador (%s)" % [zid, str(rep["rejected"])])
	# a regra realmente age: uma casa colada no lado da camera e rejeitada
	var z2: ZoneDef = H.zone("zone_hub")
	var bad_layer: Dictionary = {"structures": [{"id": "house_hall", "pos": Vector3(20.0, 0.0, 34.0), "yaw": 180.0, "tag": "t", "rank": 0.0}], "scatter": [], "features": []}
	var rep2: Dictionary = SceneryPlan.layer_report(z2, bad_layer, 1.0)
	ctx.check((rep2["rejected"] as Array).size() == 1 and int(rep2["placed"]) == 0, "casa grande perto do lado da camera e rejeitada")
	var ok_layer: Dictionary = {"structures": [{"id": "house_hall", "pos": Vector3(-20.0, 0.0, -40.0), "yaw": 0.0, "tag": "t", "rank": 0.0}], "scatter": [], "features": []}
	ctx.check(int(SceneryPlan.layer_report(z2, ok_layer, 1.0)["placed"]) == 1, "mesma casa atras do jogador e aceita")


## O plano base (build) nao conhece a camada: o digest dele nao muda (golden em test_e8s_noise) e o que sobra do base esta contido no plano com camada.
func _base_plan_intact(ctx: Variant) -> void:
	for zid: String in SceneryLayers.zone_ids():
		var z: ZoneDef = H.zone(zid)
		var th: Dictionary = SceneryTheme.for_zone(zid)
		var base: Array[Dictionary] = SceneryPlan.build(z, th, 1.0)
		var layered: Array[Dictionary] = SceneryPlan.build_layered(z, th, 1.0)
		var keys: Dictionary = {}
		for p: Dictionary in layered:
			keys["%s|%.3f|%.3f" % [p["rule"], (p["pos"] as Vector3).x, (p["pos"] as Vector3).z]] = true
		var kept: int = 0
		var drop: PackedStringArray = SceneryLayers.for_zone(zid).get("drop_rules", PackedStringArray()) as PackedStringArray
		var perimeter_ok: bool = true
		for p2: Dictionary in base:
			if keys.has("%s|%.3f|%.3f" % [p2["rule"], (p2["pos"] as Vector3).x, (p2["pos"] as Vector3).z]):
				kept += 1
			elif String(p2["kind"]) != "scatter" or drop.has(String(p2["rule"])):
				perimeter_ok = perimeter_ok and (String(p2["kind"]) == "scatter")   # perimetro e pecas fixas do base nunca somem
		ctx.check(perimeter_ok, "%s: camada so remove scatter do base (perimetro e pecas fixas intactos)" % zid)
		ctx.check(kept > base.size() / 2, "%s: maior parte do plano base preservada (%d de %d)" % [zid, kept, base.size()])
		ctx.check(SceneryPlan.digest(base) == SceneryPlan.digest(SceneryPlan.build(z, th, 1.0)), "%s: SceneryPlan.build continua puro (sem camada)" % zid)


func _export_and_local_only(ctx: Variant) -> void:
	var cfg: String = FileAccess.get_file_as_string("res://export_presets.cfg")
	var client: String = ""
	var server: String = ""
	var cur: String = ""
	for line: String in cfg.split("\n"):
		if line.begins_with("name="):
			cur = line.substr(5).strip_edges().trim_prefix("\"").trim_suffix("\"")
		elif line.begins_with("exclude_filter="):
			if cur == "Windows Client":
				client = line
			elif cur == "Windows Server":
				server = line
	for pk: String in SceneryLayers.all_packages():
		ctx.check(not client.contains("third_party/%s/" % pk), "cliente empacota " + pk)
	ctx.check(server.contains("assets/*"), "servidor nao empacota assets/*")
	ctx.check(not client.contains("local_only"), "preset do cliente nao menciona local_only")
	var gi: String = FileAccess.get_file_as_string("res://.gitignore")
	ctx.check(gi.contains("assets/third_party/local_only/"), ".gitignore ignora assets/third_party/local_only/")
	# nenhum caminho local_only nas camadas, estruturas nem no manifest
	var leak: int = 0
	for path: String in SceneryLayers.all_assets():
		leak += 1 if path.contains("local_only") else 0
	ctx.check(leak == 0, "camadas nao citam local_only")
	ctx.check(not FileAccess.get_file_as_string("res://assets/ASSET_MANIFEST.json").contains("local_only"), "manifest nao lista local_only")
