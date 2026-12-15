extends SceneTree
## SPIKE E8.5 (so medir; nada aqui entra no servidor nem no jogo): viabilidade de NavigationMesh (Recast embutido no Godot) para o pathing
## de inimigos de um futuro E9. Para cada zona monta o NavigationMeshSourceGeometryData3D a partir do chao (malha plana) + os obstaculos
## do ZoneDef (muralhas, props com colisao, arvores, portao do puzzle) como obstrucoes projetadas, assa com
## NavigationServer3D.bake_from_source_geometry_data e reporta tempo de bake, vertices/poligonos, tempo de consulta de caminho e se um
## caminho entre dois pontos contorna uma construcao. O cenario decorativo (E8.2) NAO tem colisao por desenho, entao nao entra.
## Variante B (so informativa): parse_source_geometry_data sobre o mundo FISICO real (WorldBuilder sem visuais, colisores estaticos).
## Uso: godot --headless --path . --script res://tools/spikes/navmesh_spike.gd [-- --cells=0.25,0.5 --queries=1000 --zones=zone_hub,zone_wild]
const AGENT_RADIUS: float = 0.5
const AGENT_HEIGHT: float = 1.8
const OBSTACLE_HEIGHT: float = 3.0

func _initialize() -> void:
	_run.call_deferred()


func _arg(name: String, default: String) -> String:
	for a: String in OS.get_cmdline_user_args():
		if a.begins_with("--%s=" % name):
			return a.substr(name.length() + 3)
	return default


func _run() -> void:
	await physics_frame
	var cells: PackedStringArray = _arg("cells", "0.25,0.5").split(",")
	var queries: int = int(_arg("queries", "1000"))
	var zones: PackedStringArray = _arg("zones", "zone_hub,zone_wild").split(",")
	print("[nav] Godot %s; NavigationServer3D ativo; agente r=%.2f h=%.2f" % [Engine.get_version_info()["string"], AGENT_RADIUS, AGENT_HEIGHT])
	for zid: String in zones:
		var zone: ZoneDef = WorldDef.shared().get_zone(zid)
		if zone == null:
			print("[nav] zona inexistente: ", zid)
			continue
		for cs: String in cells:
			await _measure(zone, cs.to_float(), queries)
	quit()


# ------------------------------------------------------------------ geometria

## Obstrucoes do ZoneDef como poligonos no plano XZ: [{name, poly: PackedVector3Array, rect: Rect2 (aprox. p/ teste), kind}]
func _obstacles(zone: ZoneDef) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	var c: Vector3 = zone.center
	var hx: float = zone.size.x * 0.5
	var hz: float = zone.size.y * 0.5
	var t: float = WorldBuilder.WALL_THICKNESS
	for w: Array in [["WallN", Vector3(zone.size.x, 0, t), c + Vector3(0, 0, -hz + t * 0.5)], ["WallS", Vector3(zone.size.x, 0, t), c + Vector3(0, 0, hz - t * 0.5)],
			["WallW", Vector3(t, 0, zone.size.y), c + Vector3(-hx + t * 0.5, 0, 0)], ["WallE", Vector3(t, 0, zone.size.y), c + Vector3(hx - t * 0.5, 0, 0)]]:
		out.append(_rect_obstacle(String(w[0]), w[2] as Vector3, w[1] as Vector3, "wall"))
	for p: Dictionary in zone.props:
		var pos: Vector3 = p["pos"]
		match String(p["kind"]):
			"box":
				if bool(p["collide"]):
					out.append(_rect_obstacle("Prop_" + String(p["name"]), pos, p["size"] as Vector3, "box"))
			"cylinder":
				out.append(_circle_obstacle("Prop_" + String(p["name"]), pos, float(p["radius"]), "cylinder"))
			"tree":
				out.append(_circle_obstacle("Prop_" + String(p["name"]), pos, 0.45, "tree"))
	if not zone.puzzle.is_empty():
		out.append(_rect_obstacle("PuzzleGate", zone.puzzle["gate_pos"] as Vector3, zone.puzzle["gate_size"] as Vector3, "gate"))
	return out


func _rect_obstacle(n: String, pos: Vector3, size: Vector3, kind: String) -> Dictionary:
	var hx: float = size.x * 0.5
	var hz: float = size.z * 0.5
	var poly: PackedVector3Array = PackedVector3Array([Vector3(pos.x - hx, 0, pos.z - hz), Vector3(pos.x + hx, 0, pos.z - hz), Vector3(pos.x + hx, 0, pos.z + hz), Vector3(pos.x - hx, 0, pos.z + hz)])
	return {"name": n, "poly": poly, "rect": Rect2(pos.x - hx, pos.z - hz, size.x, size.z), "kind": kind}


func _circle_obstacle(n: String, pos: Vector3, r: float, kind: String) -> Dictionary:
	var poly: PackedVector3Array = PackedVector3Array()
	for i: int in 12:
		var a: float = TAU * float(i) / 12.0
		poly.append(Vector3(pos.x + cos(a) * r, 0, pos.z + sin(a) * r))
	return {"name": n, "poly": poly, "rect": Rect2(pos.x - r, pos.z - r, r * 2.0, r * 2.0), "kind": kind}


func _navmesh(cell: float) -> NavigationMesh:
	var nm: NavigationMesh = NavigationMesh.new()
	nm.cell_size = cell
	nm.cell_height = cell
	nm.agent_radius = AGENT_RADIUS
	nm.agent_height = AGENT_HEIGHT
	nm.agent_max_climb = 0.25
	nm.agent_max_slope = 45.0
	nm.region_min_size = 2.0
	return nm


# ------------------------------------------------------------------ medicao

func _measure(zone: ZoneDef, cell: float, queries: int) -> void:
	var obs: Array[Dictionary] = _obstacles(zone)
	var nm: NavigationMesh = _navmesh(cell)
	var src: NavigationMeshSourceGeometryData3D = NavigationMeshSourceGeometryData3D.new()
	var plane: PlaneMesh = PlaneMesh.new()
	plane.size = zone.size
	src.add_mesh(plane, Transform3D(Basis.IDENTITY, zone.center))
	for o: Dictionary in obs:
		src.add_projected_obstruction(o["poly"] as PackedVector3Array, 0.0, OBSTACLE_HEIGHT, false) # carve=false: a obstrucao sofre a erosao do agent_radius (com true o raio e ignorado)
	var t0: int = Time.get_ticks_usec()
	NavigationServer3D.bake_from_source_geometry_data(nm, src)
	var bake_ms: float = float(Time.get_ticks_usec() - t0) / 1000.0
	var polys: int = nm.get_polygon_count()
	var verts: int = nm.get_vertices().size()
	print("[nav] %s cell=%.2f obstaculos=%d bake_ms=%.1f poligonos=%d vertices=%d" % [zone.id, cell, obs.size(), bake_ms, polys, verts])
	# mapa + regiao
	var map: RID = NavigationServer3D.map_create()
	NavigationServer3D.map_set_cell_size(map, cell)
	NavigationServer3D.map_set_cell_height(map, cell)
	NavigationServer3D.map_set_active(map, true)
	var region: RID = NavigationServer3D.region_create()
	NavigationServer3D.region_set_map(region, map)
	NavigationServer3D.region_set_navigation_mesh(region, nm)
	NavigationServer3D.map_force_update(map)
	var waited: int = 0
	while NavigationServer3D.map_get_iteration_id(map) < 2 and waited < 120:
		await physics_frame
		waited += 1
	print("[nav]   mapa sincronizado apos %d frames de fisica (iteration_id=%d, regioes=%d)" % [waited, NavigationServer3D.map_get_iteration_id(map), NavigationServer3D.map_get_regions(map).size()])
	var rect: Rect2 = Rect2(zone.center.x - zone.size.x * 0.5, zone.center.z - zone.size.y * 0.5, zone.size.x, zone.size.y)
	# 1) caminho que contorna a maior construcao (caixa colisora que nao e muralha)
	var big: Dictionary = {}
	var best: float = 0.0
	for o: Dictionary in obs:
		if o["kind"] == "box" and (o["rect"] as Rect2).get_area() > best:
			best = (o["rect"] as Rect2).get_area()
			big = o
	if not big.is_empty():
		var br: Rect2 = big["rect"]
		var mid: Vector2 = br.get_center()
		var off: float = br.size.x * 0.5 + 2.0
		var a: Vector3 = _snap(map, Vector3(mid.x - off, 0, mid.y))
		var b: Vector3 = _snap(map, Vector3(mid.x + off, 0, mid.y))
		var path: PackedVector3Array = NavigationServer3D.map_get_path(map, a, b, true)
		var straight: float = Vector2(a.x, a.z).distance_to(Vector2(b.x, b.z))
		var plen: float = 0.0
		for i: int in range(1, path.size()):
			plen += path[i - 1].distance_to(path[i])
		var cuts: int = 0
		var clearance: float = INF
		for i: int in range(1, path.size()):
			var n: int = int(ceil(path[i - 1].distance_to(path[i]) / 0.05))
			for k: int in range(n + 1):
				var q: Vector3 = path[i - 1].lerp(path[i], float(k) / float(maxi(n, 1)))
				var dx: float = maxf(maxf(br.position.x - q.x, 0.0), q.x - br.end.x)
				var dz: float = maxf(maxf(br.position.y - q.z, 0.0), q.z - br.end.y)
				var d: float = sqrt(dx * dx + dz * dz)
				clearance = minf(clearance, d)
				if d <= 0.0:
					cuts += 1
		if _arg("verbose", "0") == "1":
			print("[nav]   rect=", br, " caminho=", path)
		print("[nav]   contorno de '%s' (%.1fx%.1f): reta=%.2f m caminho=%.2f m pontos=%d amostras_dentro_da_construcao=%d folga_minima=%.2f m (agente r=%.2f) => %s" % [big["name"], br.size.x, br.size.y, straight, plen, path.size(), cuts, clearance, AGENT_RADIUS, "CONTORNA" if (cuts == 0 and path.size() >= 3 and plen > straight + 0.5) else "NAO CONTORNOU"])
	else:
		print("[nav]   (sem caixa colisora para teste de contorno)")
	# 2) consultas aleatorias (pontos na malha), tempo por consulta
	var rng: RandomNumberGenerator = RandomNumberGenerator.new()
	rng.seed = 12345
	var total_us: int = 0
	var ok: int = 0
	var pts: int = 0
	var worst_us: int = 0
	for i: int in queries:
		var p1: Vector3 = NavigationServer3D.map_get_random_point(map, 1, true)
		var p2: Vector3 = NavigationServer3D.map_get_random_point(map, 1, true)
		var q0: int = Time.get_ticks_usec()
		var pp: PackedVector3Array = NavigationServer3D.map_get_path(map, p1, p2, true)
		var dt: int = Time.get_ticks_usec() - q0
		total_us += dt
		worst_us = maxi(worst_us, dt)
		if pp.size() >= 2:
			ok += 1
			pts += pp.size()
	print("[nav]   %d consultas aleatorias: media=%.0f us, pior=%d us, com caminho=%d, pontos medios=%.1f" % [queries, float(total_us) / float(maxi(queries, 1)), worst_us, ok, float(pts) / float(maxi(ok, 1))])
	# area caminhavel aproximada: fracao da zona coberta (amostragem)
	var inside: int = 0
	var samples: int = 4000
	for i: int in samples:
		var s: Vector3 = Vector3(rng.randf_range(rect.position.x, rect.end.x), 0, rng.randf_range(rect.position.y, rect.end.y))
		var cp: Vector3 = NavigationServer3D.map_get_closest_point(map, s)
		if Vector2(cp.x, cp.z).distance_to(Vector2(s.x, s.z)) < cell * 1.5:
			inside += 1
	print("[nav]   cobertura caminhavel da zona ~ %.1f%% (amostras com ponto da malha a < 1.5 celulas)" % (100.0 * float(inside) / float(samples)))
	# variante B: parse dos colisores estaticos reais (so informativa)
	if cell == 0.25:
		var holder: Node3D = Node3D.new()
		root.add_child(holder)
		var zr: Node3D = WorldBuilder.build_zone(holder, zone, false)
		var nm2: NavigationMesh = _navmesh(cell)
		nm2.geometry_parsed_geometry_type = NavigationMesh.PARSED_GEOMETRY_STATIC_COLLIDERS
		var src2: NavigationMeshSourceGeometryData3D = NavigationMeshSourceGeometryData3D.new()
		var tp: int = Time.get_ticks_usec()
		NavigationServer3D.parse_source_geometry_data(nm2, src2, zr)
		var parse_ms: float = float(Time.get_ticks_usec() - tp) / 1000.0
		var tb: int = Time.get_ticks_usec()
		NavigationServer3D.bake_from_source_geometry_data(nm2, src2)
		print("[nav]   variante B (colisores reais): parse_ms=%.1f bake_ms=%.1f poligonos=%d vertices=%d (inclui topos de construcoes como ilhas)" % [parse_ms, float(Time.get_ticks_usec() - tb) / 1000.0, nm2.get_polygon_count(), nm2.get_vertices().size()])
		holder.queue_free()
	NavigationServer3D.free_rid(region)
	NavigationServer3D.free_rid(map)


func _snap(map: RID, p: Vector3) -> Vector3:
	return NavigationServer3D.map_get_closest_point(map, p)
