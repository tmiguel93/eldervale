class_name SceneryLayers
extends RefCounted
## E9: camada de cenario por zona com os kits CC0 do Quaternius (Medieval Village MegaKit + Fantasy Props MegaKit): vilarejo
## nordico-medieval (ruas de casas no anel externo, mercado, patios, acampamento) e props de fantasia (baus, barris, mesas, tochas).
## Dados puros, como o SceneryTheme. A camada e SOBREPOSTA ao plano base pelo SceneryPlan.build_layered: o plano base (e seus
## digests/golden de teste) nao muda; aqui so se acrescenta e se limpa o que o vilarejo cobriria (arvores/casas de fundo antigas).
##
## Estrutura da camada de uma zona:
##   structures: [{id (SceneryStructures), pos:Vector3, yaw:graus, tag, rank?}]   rank (0..1) so filtra pela densidade; casas = 0
##   scatter:    regras no formato do SceneryTheme (reutilizam SceneryPlan._scatter)
##   features:   pecas com luz (mesmo formato do SceneryTheme.features)
##   drop_rules: ids de regras do plano base que a camada substitui (ex.: casas de fundo antigas)
##   clear:      folga (m) ao redor de cada estrutura em que o scatter do plano base e removido
## Seguranca de camera: estrutura ALTA so e aceita se nao ocluir a area jogavel (SceneryPlan.casts_view_shadow_on).

const PACKAGES: PackedStringArray = ["quaternius_village_megakit", "quaternius_fantasy_props_megakit", "loafbrr_mines_caves", "loafbrr_dungeon_tiles"]
const PROP: String = SceneryStructures.P
const VILL: String = SceneryStructures.V
const SURVIVAL: String = "res://assets/third_party/quaternius_survival/"
const TALL_LIMIT: float = 3.0        ## estruturas acima disso passam pela regra de camera

static var _cache: Dictionary = {}


static func zone_ids() -> PackedStringArray:
	return PackedStringArray(["zone_hub", "zone_wild", "zone_ruins"])


static func for_zone(zone_id: String) -> Dictionary:
	if _cache.has(zone_id):
		return _cache[zone_id] as Dictionary
	var t: Dictionary = {}
	match zone_id:
		"zone_hub": t = _hub()
		"zone_wild": t = _wild()
		"zone_ruins": t = _ruins()
	_cache[zone_id] = t
	return t


static func _s(id: String, x: float, z: float, yaw: float, tag: String, rank: float = 0.0) -> Dictionary:
	return {"id": id, "pos": Vector3(x, 0.0, z), "yaw": yaw, "tag": tag, "rank": rank}


static func _p(names: Array) -> Array:
	var out: Array = []
	for n: Variant in names:
		out.append(PROP + String(n) + SceneryStructures.EXT)
	return out


# ------------------------------------------------------------------ vila (Greenwood): ruas nordico-medievais ao redor da praca

static func _hub() -> Dictionary:
	var st: Array = []
	# rua norte (fundo, atras do jogador): fachadas voltadas para +z; estalagem-salao e casas longas
	st.append(_s("house_hall", -24.0, -39.0, 0.0, "north_row"))
	st.append(_s("house_long", -11.0, -39.0, 0.0, "north_row"))
	st.append(_s("house_medium", 1.0, -38.0, 0.0, "north_row"))
	st.append(_s("house_small", 11.0, -39.0, 0.0, "north_row"))
	st.append(_s("house_medium", 22.0, -38.0, 0.0, "north_row"))
	st.append(_s("house_hut", 32.0, -37.0, 0.0, "north_row"))
	# rua oeste (fundo): fachadas voltadas para +x
	st.append(_s("house_long", -39.0, -20.0, 90.0, "west_row"))
	st.append(_s("house_medium", -38.0, -8.0, 90.0, "west_row"))
	st.append(_s("house_small", -38.0, 3.0, 90.0, "west_row"))
	st.append(_s("house_hall", -39.0, 14.0, 90.0, "west_row"))
	st.append(_s("house_hut", -38.0, 25.0, 90.0, "west_row"))
	# lados da camera (S/E): so bem longe da area jogavel (regra de camera)
	st.append(_s("house_hall", -22.0, 52.0, 180.0, "south_row"))
	st.append(_s("house_long", -4.0, 53.0, 180.0, "south_row"))
	st.append(_s("house_medium", 14.0, 52.0, 180.0, "south_row"))
	st.append(_s("house_long", 52.0, -22.0, 270.0, "east_row"))
	st.append(_s("house_medium", 52.0, -8.0, 270.0, "east_row"))
	st.append(_s("house_small", 52.0, 14.0, 270.0, "east_row"))
	st.append(_s("house_hall", 52.0, 28.0, 270.0, "east_row"))
	# mercado na calcada norte (entre as casas e a cerca), patios de oficio, carroca, acampamento do canto SO
	for i: int in 6:
		st.append(_s("stall_market" if i % 2 == 0 else "stall_market_b", -22.0 + 9.0 * float(i), -32.6, 0.0, "market", 0.05 * float(i)))
	st.append(_s("smithy_yard", -33.0, 6.0, 90.0, "yard"))
	st.append(_s("farm_yard", -33.0, -14.0, 90.0, "yard", 0.2))
	st.append(_s("cart_stop", 33.5, -14.0, 270.0, "yard", 0.3))
	st.append(_s("farm_yard", 33.5, 16.0, 270.0, "yard", 0.45))
	st.append(_s("camp", -36.0, 37.0, 200.0, "camp"))
	st.append(_s("street_x", 0.0, -33.0, 0.0, "street"))
	st.append(_s("street_z", -33.5, 0.0, 0.0, "street"))
	var scatter: Array = [
		{"id": "p_barrels", "assets": _p(["Barrel", "Barrel_Apples"]), "count": 10, "region": "path_edge", "height": [0.85, 1.0], "min_dist": 3.0, "cls": "flat", "shadow": true},
		{"id": "p_crates", "assets": _p(["Crate_Wooden", "Crate_Metal"]), "count": 7, "region": "path_edge", "height": [0.8, 1.05], "min_dist": 3.5, "cls": "flat", "shadow": true},
		{"id": "p_buckets", "assets": _p(["Bucket_Wooden_1", "Bucket_Metal", "Pot_1"]), "count": 8, "region": "path_edge", "height": [0.2, 0.3], "min_dist": 2.5, "cls": "flat", "shadow": false},
		{"id": "p_benches", "assets": _p(["Bench"]), "count": 5, "region": "path_edge", "height": [0.5, 0.55], "min_dist": 5.0, "cls": "flat", "shadow": true},
		{"id": "p_sacks", "assets": _p(["Bag", "Pouch_Large"]), "count": 6, "region": "path_edge", "height": [0.45, 0.8], "min_dist": 3.0, "cls": "flat", "shadow": true},
	]
	var feats: Array = [
		{"id": "camp_fire", "asset": SURVIVAL + "Bonfire_Fire.glb", "pos": Vector3(-40.5, 0.0, 40.0), "height": 1.0, "yaw": 0.0, "shadow": true,
			"light": {"color": Color(1.0, 0.55, 0.24), "energy": 2.2, "range": 10.0, "flame_y": 0.95, "flame_size": 1.5, "flicker": 0.3}},
		{"id": "market_torch_a", "asset": SURVIVAL + "WoodenTorch_Fire.glb", "pos": Vector3(-26.0, 0.0, -31.2), "height": 2.2, "yaw": 0.0, "shadow": false,
			"light": {"color": Color(1.0, 0.62, 0.3), "energy": 1.6, "range": 9.0, "flame_y": 1.95, "flame_size": 0.8, "flicker": 0.25}},
		{"id": "market_torch_b", "asset": SURVIVAL + "WoodenTorch_Fire.glb", "pos": Vector3(24.0, 0.0, -31.2), "height": 2.2, "yaw": 0.0, "shadow": false,
			"light": {"color": Color(1.0, 0.62, 0.3), "energy": 1.6, "range": 9.0, "flame_y": 1.95, "flame_size": 0.8, "flicker": 0.25}},
	]
	return {"structures": st, "scatter": scatter, "features": feats, "drop_rules": PackedStringArray(["backdrop_houses"]), "clear": 1.0}


# ------------------------------------------------------------------ mata selvagem: acampamento de viajantes e carroca

static func _wild() -> Dictionary:
	var st: Array = [
		_s("camp", 170.0, 15.5, 180.0, "camp"),
		_s("cart_stop", 190.0, -9.5, 0.0, "yard"),
		_s("farm_yard", 214.0, 14.0, 40.0, "yard", 0.4),
	]
	var scatter: Array = [
		{"id": "p_barrels", "assets": _p(["Barrel", "Barrel_Apples"]), "count": 4, "region": "path_edge", "height": [0.85, 1.0], "min_dist": 8.0, "cls": "flat", "shadow": true},
		{"id": "p_crates", "assets": _p(["Crate_Wooden", "Crate_Metal"]), "count": 3, "region": "path_edge", "height": [0.8, 1.05], "min_dist": 9.0, "cls": "flat", "shadow": true},
	]
	return {"structures": st, "scatter": scatter, "features": [], "drop_rules": PackedStringArray(), "clear": 0.5}


# ------------------------------------------------------------------ ruinas: restos de um acampamento saqueado

static func _ruins() -> Dictionary:
	var scatter: Array = [
		{"id": "p_ruin_crates", "assets": _p(["Crate_Wooden", "Crate_Metal", "Barrel"]), "count": 8, "region": "inside", "inset": 3.0, "height": [0.8, 1.05], "min_dist": 6.0, "cls": "flat", "shadow": true},
		{"id": "p_ruin_chests", "assets": _p(["Crate_Wooden","Crate_Metal"]), "count": 3, "region": "inside", "inset": 3.0, "height": [0.6, 0.7], "min_dist": 14.0, "cls": "flat", "shadow": true},
		{"id": "p_ruin_stands", "assets": _p(["WeaponStand", "Cage_Small", "Anvil_Log"]), "count": 4, "region": "inside", "inset": 3.0, "height": [0.9, 1.1], "min_dist": 10.0, "cls": "flat", "shadow": true},
		{"id": "p_ruin_bones", "assets": _p(["Chain_Coil", "Rope_1", "Shield_Wooden", "Sword_Bronze"]), "count": 10, "region": "inside", "inset": 2.0, "height": [0.1, 0.3], "min_dist": 4.0, "cls": "flat", "shadow": false},
	]
	return {"structures": [], "scatter": scatter, "features": [], "drop_rules": PackedStringArray(), "clear": 0.0}


# ------------------------------------------------------------------ vitrines (cenas de teste; sem zona)

## Vitrines de montagens sem zona propria: "mines" (mina/caverna) e "dungeon" (masmorra). Mesmo formato de `structures` da camada;
## servem para a bancada (tools/shots/pack_lab.gd --showcase) e para testes. Quando houver uma zona de mina, e so mover para `for_zone`.
static func showcase(id: String) -> Dictionary:
	match id:
		"mines":
			return {"structures": [
				_s("mine_entrance", 0.0, 0.0, 0.0, "mine"), _s("mine_tunnel", 24.0, 8.0, 90.0, "mine"),
				_s("cave_face", -8.0, 26.0, 0.0, "cave"), _s("mine_rail_line", 22.0, 26.0, 0.0, "mine")], "scatter": [], "features": [],
				"drop_rules": PackedStringArray(), "clear": 0.0}
		"dungeon":
			return {"structures": [_s("dungeon_hall", 0.0, 0.0, 0.0, "dungeon"), _s("dungeon_stairs", 16.0, 8.0, 0.0, "dungeon")],
				"scatter": [], "features": [], "drop_rules": PackedStringArray(), "clear": 0.0}
	return {}


static func showcase_ids() -> PackedStringArray:
	return PackedStringArray(["mines", "dungeon"])


## Pacotes (pastas de assets/third_party) usados por camadas e vitrines.
static func all_packages() -> PackedStringArray:
	return PackedStringArray(["quaternius_village_megakit", "quaternius_fantasy_props_megakit", "loafbrr_mines_caves", "loafbrr_dungeon_tiles"])


# ------------------------------------------------------------------ utilitarios

## Todo caminho de asset citado pela camada (estruturas + scatter + features) para testes e export.
static func all_assets() -> PackedStringArray:
	var seen: Dictionary = {}
	var layers: Array = []
	for zid: String in zone_ids():
		layers.append(for_zone(zid))
	for sid: String in showcase_ids():
		layers.append(showcase(sid))
	for layer: Dictionary in layers:
		for s: Dictionary in layer.get("structures", []):
			for pt: Dictionary in SceneryStructures.parts_for(String(s["id"])):
				seen[String(pt["asset"])] = true
		for rule: Dictionary in layer.get("scatter", []):
			for a: Variant in rule["assets"]:
				seen[String(a)] = true
		for f: Dictionary in layer.get("features", []):
			seen[String(f["asset"])] = true
	var out: PackedStringArray = PackedStringArray(seen.keys())
	out.sort()
	return out
