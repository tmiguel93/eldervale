class_name SceneryStructures
extends RefCounted
## E9: estruturas COMPOSTAS (casas, barracas de mercado, acampamento) montadas com pecas modulares CC0 do Quaternius Medieval
## Village MegaKit e do Fantasy Props MegaKit. Dados puros: cada estrutura e uma lista de pecas {asset, off:Vector3, yaw:graus, scale}
## em coordenadas locais (origem = centro da base no chao; +z = frente). O SceneryLayers escolhe onde ficam; o SceneryPlan transforma
## em colocacoes sem recentralizar (as pecas modulares tem o pivo no lugar certo) e o SceneryBuilder as instancia em MultiMesh.
## Somente visual: nenhuma estrutura tem colisao (ficam no anel externo, fora da area jogavel, ou sao decoracao baixa).

const V: String = "res://assets/third_party/quaternius_village_megakit/"
const P: String = "res://assets/third_party/quaternius_fantasy_props_megakit/"
const M: String = "res://assets/third_party/loafbrr_mines_caves/"
const D: String = "res://assets/third_party/loafbrr_dungeon_tiles/"
const EXT: String = ".gltf"
const MODULE: float = 2.0           ## largura de um modulo de parede
const WALL_H: float = 3.12          ## altura da parede
## Guinada (graus) para a face EXTERNA da parede apontar para +z local (calibrado na bancada: tools/shots/run_pack.sh --struct).
const WALL_YAW: float = 0.0

static var _cache: Dictionary = {}


static func v(name: String) -> String:
	return V + name + EXT


static func p(name: String) -> String:
	return P + name + EXT


static func m(name: String) -> String:
	return M + name + EXT


static func d(name: String) -> String:
	return D + name + EXT


static func part(asset: String, off: Vector3, yaw: float = 0.0, scale: float = 1.0) -> Dictionary:
	return {"asset": asset, "off": off, "yaw": yaw, "scale": scale}


## Ids das estruturas do catalogo.
static func ids() -> PackedStringArray:
	return PackedStringArray(catalog().keys())


static func parts_for(id: String) -> Array:
	var c: Dictionary = catalog()
	return (c[id] as Dictionary)["parts"] if c.has(id) else []


## {id: {parts, radius (m, raio horizontal que contem tudo), height (m), flat_half}}. Cacheado.
static func catalog() -> Dictionary:
	if not _cache.is_empty():
		return _cache
	var c: Dictionary = {}
	c["house_small"] = _pack(house(2, 3, "plaster", 0, 1))
	c["house_medium"] = _pack(house(3, 3, "plaster", 1, 1))
	c["house_long"] = _pack(house(3, 4, "brick", 1, 2))
	c["house_hall"] = _pack(house(4, 4, "brick", 1, 2))
	c["house_hut"] = _pack(house(2, 2, "plaster", 0, 0))
	c["stall_market"] = _pack(market_stall(0))
	c["stall_market_b"] = _pack(market_stall(1))
	c["camp"] = _pack(camp())
	c["smithy_yard"] = _pack(smithy_yard())
	c["farm_yard"] = _pack(farm_yard())
	c["fence_run"] = _pack(fence_run(6))
	c["mine_entrance"] = _pack(mine_entrance())
	c["mine_tunnel"] = _pack(mine_tunnel(3))
	c["cave_face"] = _pack(cave_face())
	c["mine_rail_line"] = _pack(mine_rail_line(4))
	c["dungeon_hall"] = _pack(dungeon_hall())
	c["dungeon_stairs"] = _pack(dungeon_stairs())
	c["street_x"] = _pack(street(30, 2), Vector2(30.0, 2.0))
	c["street_z"] = _pack(street_z(30, 2), Vector2(2.0, 30.0))
	c["cart_stop"] = _pack(cart_stop())
	_cache = c
	return c


## `flat_half` (opcional): estrutura so de chao (rua); meia-largura (x, z) do retangulo que ela cobre. Nao passa pela regra de camera.
static func _pack(parts: Array, flat_half: Vector2 = Vector2.ZERO) -> Dictionary:
	var r: float = 0.0
	var h: float = 0.0
	for pt: Dictionary in parts:
		var o: Vector3 = pt["off"]
		r = maxf(r, Vector2(o.x, o.z).length())
		h = maxf(h, o.y + nominal_height(String(pt["asset"])))
	return {"parts": parts, "radius": r + 1.2, "height": h, "flat_half": flat_half}


## Alturas nominais (m) das pecas altas, para a regra de camera (nao carrega arte).
static func nominal_height(asset: String) -> float:
	var n: String = asset.get_file().get_basename()
	if n.begins_with("Roof_RoundTiles") or n.begins_with("Roof_Front"):
		return 4.9
	if n.begins_with("Wall_") or n.begins_with("Corner_"):
		return WALL_H
	if n.begins_with("Prop_Chimney"):
		return 3.2
	if n.begins_with("Stall"):
		return 2.7
	if n.begins_with("Wall_Mines") or n.begins_with("Wall_Caves") or n.begins_with("Cave_Pillar") or n.begins_with("Pillar_"):
		return 4.4
	if n.begins_with("Tunnel") or n.begins_with("Post_") or n.begins_with("Ladder"):
		return 3.8
	return 1.2


# ------------------------------------------------------------------ casas

## Casa de nx x nz modulos (2 m cada), cumeeira ao longo de z. `style`: "plaster" ou "brick". `doors`: numero de portas na frente.
## `windows`: 0 = nenhuma, 1 = janelas nas paredes laterais, 2 = tambem na frente. Pecas na ordem: paredes, cantos, telhado, empenas, extras.
static func house(nx: int, nz: int, style: String, doors: int, windows: int) -> Array:
	var out: Array = []
	var plain: String = "Wall_Plaster_Straight" if style == "plaster" else "Wall_UnevenBrick_Straight"
	var door: String = "Wall_Plaster_Door_Round" if style == "plaster" else "Wall_UnevenBrick_Door_Round"
	var win: String = "Wall_Plaster_Window_Wide_Flat" if style == "plaster" else "Wall_UnevenBrick_Window_Wide_Round"
	var thin: String = "Wall_Plaster_Window_Thin_Round" if style == "plaster" else "Wall_UnevenBrick_Window_Thin_Round"
	var hw: float = float(nx) * MODULE * 0.5
	var hd: float = float(nz) * MODULE * 0.5
	# frente (+z) e fundo (-z): ao longo de x
	for side: int in [1, -1]:
		for i: int in nx:
			var x: float = -hw + MODULE * (float(i) + 0.5)
			var name: String = plain
			if side == 1:
				if doors > 0 and i == (nx - 1) / 2:
					name = door
				elif windows >= 2 and i != (nx - 1) / 2:
					name = win
			elif windows >= 1 and i == nx / 2:
				name = thin
			out.append(part(v(name), Vector3(x, 0.0, float(side) * hd), WALL_YAW + (0.0 if side == 1 else 180.0)))
	# laterais (+x e -x): ao longo de z
	for side2: int in [1, -1]:
		for j: int in nz:
			var z: float = -hd + MODULE * (float(j) + 0.5)
			var name2: String = plain
			if windows >= 1 and (j == 1 or (nz >= 4 and j == nz - 2)):
				name2 = win
			elif windows >= 1 and j == 0:
				name2 = thin
			out.append(part(v(name2), Vector3(float(side2) * hw, 0.0, z), WALL_YAW + (90.0 if side2 == 1 else -90.0)))
	for sx: int in [1, -1]:
		for sz: int in [1, -1]:
			out.append(part(v("Corner_ExteriorWide_Wood"), Vector3(float(sx) * hw, 0.0, float(sz) * hd)))
	var roof_w: int = nx * 2
	var roof_d: int = nz * 2
	out.append(part(v(_roof_name(roof_w, roof_d)), Vector3(0.0, WALL_H, 0.0)))
	for gz: int in [1, -1]:
		out.append(part(v("Roof_Front_Brick%d" % clampi(roof_w, 4, 8)), Vector3(0.0, WALL_H, float(gz) * hd), 0.0 if gz == 1 else 180.0))
	if nz >= 3:
		out.append(part(v("Prop_Chimney"), Vector3(hw * 0.55, WALL_H - 0.4, -hd * 0.3)))
	return out


static func _roof_name(w: int, d: int) -> String:
	var opts: Array = [[4, 4], [6, 4], [6, 6], [6, 8], [8, 8], [6, 10]]
	var best: String = "Roof_RoundTiles_6x6"
	var best_score: float = 1e9
	for o: Array in opts:
		var s: float = absf(float(o[0] - w)) * 2.0 + absf(float(o[1] - d))
		if s < best_score:
			best_score = s
			best = "Roof_RoundTiles_%dx%d" % [o[0], o[1]]
	return best


# ------------------------------------------------------------------ mercado, acampamento, patios (baixos)

static func market_stall(variant: int) -> Array:
	var out: Array = []
	if variant == 0:
		out.append(part(p("Stall_Empty"), Vector3.ZERO))
		out.append(part(p("Barrel_Apples"), Vector3(1.5, 0.0, 0.4), 20.0))
		out.append(part(p("FarmCrate_Apple"), Vector3(-1.4, 0.0, 0.6), 8.0))
		out.append(part(p("Bag"), Vector3(0.4, 0.0, 1.0), 40.0))
	else:
		out.append(part(p("Stall_Cart_Empty"), Vector3.ZERO))
		out.append(part(p("Crate_Wooden"), Vector3(2.0, 0.0, 0.7), 12.0, 0.8))
		out.append(part(p("Barrel"), Vector3(-2.6, 0.0, 0.6), 0.0))
		out.append(part(p("Pouch_Large"), Vector3(-0.6, 0.0, 1.0), 70.0))
	return out


static func camp() -> Array:
	return [
		part(p("Table_Large"), Vector3(0.0, 0.0, 0.0), 0.0),
		part(p("Bench"), Vector3(0.0, 0.0, 1.1), 0.0),
		part(p("Stool"), Vector3(-1.9, 0.0, -0.2), 30.0),
		part(p("Crate_Metal"), Vector3(2.4, 0.0, -1.2), -20.0),
		part(p("Barrel"), Vector3(-2.2, 0.0, -1.6), 0.0),
		part(p("Barrel"), Vector3(-1.5, 0.0, -2.0), 0.0, 0.9),
		part(p("Cauldron"), Vector3(3.3, 0.0, 0.8), 0.0),
		part(p("Bucket_Wooden_1"), Vector3(2.7, 0.0, 1.8), 25.0),
		part(p("WeaponStand"), Vector3(-3.0, 0.0, 1.2), 90.0),
		part(p("Torch_Metal"), Vector3(1.4, 1.2, -1.9), 0.0),
		part(p("Candle_1"), Vector3(0.3, 0.81, 0.1)),
		part(p("Mug"), Vector3(-0.6, 0.81, 0.1)),
	]


static func smithy_yard() -> Array:
	return [
		part(p("Anvil_Log"), Vector3(0.0, 0.0, 0.0), 20.0),
		part(p("Workbench"), Vector3(2.6, 0.0, -0.6), 0.0),
		part(p("Barrel_Holder"), Vector3(-2.4, 0.0, -0.8), 0.0),
		part(p("Dummy"), Vector3(-1.2, 0.0, 3.0), 160.0),
		part(p("WeaponStand"), Vector3(2.6, 0.0, 2.4), 200.0),
		part(p("Bucket_Metal"), Vector3(1.0, 0.0, 0.9)),
		part(p("Whetstone"), Vector3(3.9, 0.0, -0.3)),
		part(p("Crate_Metal"), Vector3(-3.5, 0.0, 1.4), 15.0),
	]


static func farm_yard() -> Array:
	return [
		part(v("Prop_Wagon"), Vector3(0.0, 0.0, 0.0), 0.0),
		part(p("FarmCrate_Apple"), Vector3(3.0, 0.0, 0.3)),
		part(p("FarmCrate_Empty"), Vector3(3.9, 0.0, 0.9), 40.0),
		part(p("Barrel"), Vector3(-2.5, 0.0, 2.2)),
		part(p("Barrel"), Vector3(-1.8, 0.0, 2.6), 0.0, 0.9),
		part(v("Prop_Crate"), Vector3(2.4, 0.0, 2.4), 25.0),
	]


static func cart_stop() -> Array:
	return [
		part(v("Prop_Wagon"), Vector3(0.0, 0.0, 0.0), 90.0),
		part(p("Barrel"), Vector3(2.0, 0.0, 1.6)),
		part(p("Crate_Wooden"), Vector3(-2.2, 0.0, 1.8), 15.0, 0.8),
		part(p("Rope_1"), Vector3(1.0, 0.0, 2.4)),
	]


static func fence_run(n: int) -> Array:
	var out: Array = []
	var names: Array = ["Prop_WoodenFence_Single", "Prop_WoodenFence_Extension1", "Prop_WoodenFence_Single", "Prop_WoodenFence_Extension2"]
	for i: int in n:
		out.append(part(v(String(names[i % names.size()])), Vector3(-float(n) + 2.0 * (float(i) + 0.5), 0.0, 0.0)))
	return out


# ------------------------------------------------------------------ mina e masmorra (Loafbrr, CC0): modelos catalogados + montagens de teste

## Boca de mina: paredes de rocha com a entrada ao centro (frente = +z), trilho e vagoneta saindo dela.
static func mine_entrance() -> Array:
	var out: Array = []
	var names: Array = ["Wall_Mines_A", "Wall_Mines_C", "Wall_Mines_Entrance_A", "Wall_Mines_B", "Wall_Mines_D"]
	for i: int in names.size():
		out.append(part(m(String(names[i])), Vector3(-8.8 + 4.4 * float(i), 0.0, 0.0), 180.0))
	out.append(part(m("Wall_Mines_Corner"), Vector3(-11.4, 0.0, 1.4), 90.0))
	for i2: int in 3:
		out.append(part(m("Ground_Mines_A" if i2 != 1 else "Ground_Mines_B"), Vector3(0.0, 0.02, 2.1 + 4.2 * float(i2))))
	for i3: int in 3:
		out.append(part(m("Rail_A"), Vector3(0.0, 0.04, 2.0 + 4.0 * float(i3)), 90.0))
	out.append(part(m("Rail_End"), Vector3(0.0, 0.04, 14.0), 90.0))
	out.append(part(m("Mine_Cart_AB_grp"), Vector3(0.0, 0.62, 8.0), 90.0))
	out.append(part(m("Post_Reinforced_A"), Vector3(-2.0, 0.0, 0.9)))
	out.append(part(m("Post_Reinforced_B"), Vector3(2.0, 0.0, 0.9)))
	out.append(part(m("Beam_A"), Vector3(0.0, 3.6, 0.9)))
	out.append(part(p("Torch_Metal"), Vector3(-2.6, 2.2, 0.5), 180.0))
	out.append(part(p("Crate_Wooden"), Vector3(3.4, 0.0, 3.4), 20.0, 0.8))
	out.append(part(p("Barrel"), Vector3(-3.6, 0.0, 3.0)))
	return out


## Trecho de tunel de `n` segmentos (4,6 m) ao longo de z, com escoras e trilho.
static func mine_tunnel(n: int) -> Array:
	var out: Array = []
	for i: int in n:
		var z: float = 4.6 * (float(i) - float(n - 1) * 0.5)
		out.append(part(m("Tunnel_A" if i % 2 == 0 else "Tunnel_B"), Vector3(0.0, 1.0, z)))
		out.append(part(m("Post_A"), Vector3(-1.3, 0.0, z + 2.3)))
		out.append(part(m("Post_A"), Vector3(1.3, 0.0, z + 2.3)))
		out.append(part(m("Rail_B"), Vector3(0.0, 0.04, z), 90.0))
	return out


## Parede de caverna: 4 paineis de rocha lado a lado com pedras e pilar.
static func cave_face() -> Array:
	var out: Array = []
	var names: Array = ["Wall_Caves_A", "Wall_Caves_B", "Wall_Caves_C", "Wall_Caves_D"]
	for i: int in names.size():
		out.append(part(m(String(names[i])), Vector3(-7.2 + 4.8 * float(i), 0.0, 0.0), 180.0))
	out.append(part(m("Cave_Pillar_A"), Vector3(-9.6, 0.0, 0.8)))
	out.append(part(m("Cave_Pillar_B"), Vector3(9.8, 0.0, 0.6)))
	out.append(part(m("Cave_Rocks_A"), Vector3(-3.0, 0.0, 2.0), 30.0))
	out.append(part(m("Cave_Rocks_C"), Vector3(4.0, 0.0, 2.4), 110.0))
	for i2: int in 4:
		out.append(part(m("Ground_Cave_A" if i2 % 2 == 0 else "Ground_Cave_B"), Vector3(-7.2 + 4.8 * float(i2), 0.02, 3.0)))
	return out


static func mine_rail_line(n: int) -> Array:
	var out: Array = []
	for i: int in n:
		out.append(part(m("Rail_A" if i % 2 == 0 else "Rail_C"), Vector3(4.0 * (float(i) - float(n - 1) * 0.5), 0.04, 0.0)))
	out.append(part(m("Rail_End"), Vector3(4.0 * (float(n) * 0.5), 0.04, 0.0)))
	out.append(part(m("Mine_Cart_BB_grp"), Vector3(-1.0, 0.62, 0.0)))
	out.append(part(m("Ladder_Short"), Vector3(-3.0, 0.0, -2.2)))
	out.append(part(p("Bucket_Metal"), Vector3(2.4, 0.0, 1.2)))
	out.append(part(p("Pickaxe_Bronze"), Vector3(0.6, 0.05, 1.4), 70.0))
	return out


## Salao de masmorra: fileira de paredes (inteira, porta, janela, rachada), pilares e restos de piso.
static func dungeon_hall() -> Array:
	var out: Array = []
	var names: Array = ["Wall_Wall_A", "Wall_Window_A_A", "Wall_Entrance_B_A", "Wall_Wall_Broken_A", "Wall_Wall_A"]
	for i: int in names.size():
		out.append(part(d(String(names[i])), Vector3(-8.0 + 4.0 * float(i), 0.0, 0.0)))
	for i2: int in 3:
		out.append(part(d("Pillar_A_1" if i2 != 1 else "Pillar_B_2"), Vector3(-6.0 + 6.0 * float(i2), 0.0, 3.5)))
	out.append(part(d("Decor_FloorBricks_1"), Vector3(-2.0, 0.0, 2.0)))
	out.append(part(d("Decor_FloorBricks_2"), Vector3(3.0, 0.0, 4.5), 40.0))
	out.append(part(d("Decor_FloorBricks_3"), Vector3(0.5, 0.0, 6.0), 120.0))
	out.append(part(p("Chandelier"), Vector3(0.0, 5.0, 3.0)))
	return out


static func dungeon_stairs() -> Array:
	return [
		part(d("Platform_Stairs_B_1"), Vector3(0.0, 0.0, 0.0)),
		part(d("Platform_A"), Vector3(0.0, 0.0, -4.0)),
		part(d("Pillar_C_1"), Vector3(-2.2, 0.0, 2.2)),
		part(d("Pillar_C_1"), Vector3(2.2, 0.0, 2.2)),
		part(d("Pillar_D_1"), Vector3(-2.2, 0.0, -6.2)),
		part(d("Pillar_D_1"), Vector3(2.2, 0.0, -6.2)),
	]


## Rua calcada: `n` modulos de 2 m ao longo de x por `w` fileiras (z). Pecas planas (so chao, sem sombra).
static func street(n: int, w: int) -> Array:
	var out: Array = []
	for i: int in n:
		for j: int in w:
			out.append(part(v("Floor_UnevenBrick" if (i + j) % 3 != 0 else "Floor_Brick"), Vector3(-float(n) + 2.0 * (float(i) + 0.5), 0.02, -float(w) + 2.0 * (float(j) + 0.5))))
	return out


## Igual a `street`, mas ao longo de z.
static func street_z(n: int, w: int) -> Array:
	var out: Array = []
	for i: int in n:
		for j: int in w:
			out.append(part(v("Floor_UnevenBrick" if (i + j) % 3 != 0 else "Floor_Brick"), Vector3(-float(w) + 2.0 * (float(j) + 0.5), 0.02, -float(n) + 2.0 * (float(i) + 0.5))))
	return out


## Todo caminho de asset usado pelas estruturas (para testes e manifest).
static func all_assets() -> PackedStringArray:
	var seen: Dictionary = {}
	var c: Dictionary = catalog()
	for id: Variant in c:
		for pt: Dictionary in (c[id] as Dictionary)["parts"]:
			seen[String(pt["asset"])] = true
	var out: PackedStringArray = PackedStringArray(seen.keys())
	out.sort()
	return out
