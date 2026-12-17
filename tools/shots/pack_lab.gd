extends SceneTree
## E9: bancada de pecas (dev; nao faz parte do jogo). Mostra modelos em grade com rotulo e salva um PNG.
## Uso: SHOT_DIR=<pasta> xvfb-run godot --path . --rendering-driver opengl3 --script res://tools/shots/pack_lab.gd -- \
##   --prefix res://assets/third_party/quaternius_village_megakit/ --names A,B,C [--ext gltf] [--cols 6] [--space 5] [--yaw 35] [--out grade]
## `--struct id` (de SceneryStructures) monta uma estrutura composta no lugar da grade.
var out_dir: String = ""

func _initialize() -> void:
	out_dir = OS.get_environment("SHOT_DIR")
	_run.call_deferred()

func _arg(args: PackedStringArray, key: String, def: String) -> String:
	var i: int = args.find(key)
	return args[i + 1] if i >= 0 and i + 1 < args.size() else def

func _run() -> void:
	var args: PackedStringArray = OS.get_cmdline_user_args()
	var prefix: String = _arg(args, "--prefix", "")
	var ext: String = _arg(args, "--ext", "gltf")
	var cols: int = int(_arg(args, "--cols", "6"))
	var space: float = float(_arg(args, "--space", "5"))
	var yaw: float = float(_arg(args, "--yaw", "35"))
	var out_name: String = _arg(args, "--out", "pack_grid")
	var names: PackedStringArray = _arg(args, "--names", "").split(",", false)
	var stage: Node3D = Node3D.new()
	root.add_child(stage)
	var env: Environment = Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.32, 0.36, 0.42)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.7, 0.72, 0.8)
	env.ambient_light_energy = 0.8
	var we: WorldEnvironment = WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var sun: DirectionalLight3D = DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, -30, 0)
	sun.light_energy = 1.3
	root.add_child(sun)
	var rows: int = int(ceil(float(names.size()) / float(cols)))
	var struct_id: String = _arg(args, "--struct", "")
	var lowest: Vector3 = Vector3.ZERO
	var showcase_id: String = _arg(args, "--showcase", "")
	if showcase_id != "":
		var sc: Dictionary = preload("res://scripts/scenery/scenery_layers.gd").showcase(showcase_id)
		var ids: PackedStringArray = PackedStringArray()
		for ss: Dictionary in sc["structures"]:
			for part2: Dictionary in preload("res://scripts/scenery/scenery_structures.gd").parts_for(String(ss["id"])):
				var ps3: PackedScene = load(String(part2["asset"])) as PackedScene
				if ps3 == null:
					print("[pack] FALTA ", part2["asset"])
					continue
				var n3: Node3D = ps3.instantiate() as Node3D
				var b3: Basis = Basis(Vector3.UP, deg_to_rad(float(ss["yaw"])))
				n3.transform = Transform3D(b3 * Basis(Vector3.UP, deg_to_rad(float(part2.get("yaw", 0.0)))).scaled(Vector3.ONE * float(part2.get("scale", 1.0))), (ss["pos"] as Vector3) + b3 * (part2["off"] as Vector3))
				stage.add_child(n3)
		cols = 3
		rows = 3
		space = float(_arg(args, "--space", "16"))
	elif struct_id != "":
		var sids: PackedStringArray = struct_id.split(",", false)
		cols = int(_arg(args, "--cols", str(mini(sids.size(), 4))))
		rows = int(ceil(float(sids.size()) / float(cols)))
		space = float(_arg(args, "--space", "14"))
		for si: int in sids.size():
			var org: Vector3 = Vector3(float(si % cols) * space, 0.0, float(si / cols) * space)
			for part: Dictionary in preload("res://scripts/scenery/scenery_structures.gd").parts_for(sids[si]):
				var ps: PackedScene = load(String(part["asset"])) as PackedScene
				if ps == null:
					print("[pack] FALTA ", part["asset"])
					continue
				var n: Node3D = ps.instantiate() as Node3D
				var off: Vector3 = part["off"]
				n.transform = Transform3D(Basis(Vector3.UP, deg_to_rad(float(part.get("yaw", 0.0)))).scaled(Vector3.ONE * float(part.get("scale", 1.0))), org + off)
				stage.add_child(n)
			var lb2: Label3D = Label3D.new()
			lb2.text = sids[si]
			lb2.font_size = 48
			lb2.pixel_size = 0.014
			lb2.billboard = BaseMaterial3D.BILLBOARD_ENABLED
			lb2.no_depth_test = true
			lb2.position = org + Vector3(0, 0.1, space * 0.42)
			stage.add_child(lb2)
	else:
		for i: int in names.size():
			var ps2: PackedScene = load(prefix + names[i] + "." + ext) as PackedScene
			if ps2 == null:
				print("[pack] FALTA ", names[i])
				continue
			var n2: Node3D = ps2.instantiate() as Node3D
			var c: int = i % cols
			var r: int = i / cols
			n2.position = Vector3(float(c) * space, 0.0, float(r) * space)
			stage.add_child(n2)
			var lb: Label3D = Label3D.new()
			lb.text = names[i]
			lb.font_size = 40
			lb.pixel_size = 0.012
			lb.billboard = BaseMaterial3D.BILLBOARD_ENABLED
			lb.no_depth_test = true
			lb.position = n2.position + Vector3(0, -0.1, space * 0.45)
			stage.add_child(lb)
	var floor_mesh: MeshInstance3D = MeshInstance3D.new()
	var pm: PlaneMesh = PlaneMesh.new()
	pm.size = Vector2(space * float(cols) + 20.0, space * float(rows) + 20.0)
	floor_mesh.mesh = pm
	floor_mesh.position = Vector3(space * float(cols - 1) * 0.5, -0.02, space * float(rows - 1) * 0.5)
	var fm: StandardMaterial3D = StandardMaterial3D.new()
	fm.albedo_color = Color(0.22, 0.3, 0.2)
	floor_mesh.material_override = fm
	root.add_child(floor_mesh)
	var cam: Camera3D = Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	var span: float = maxf(space * float(cols), space * float(rows)) * 1.1 + 4.0
	cam.size = span * float(_arg(args, "--zoom", "1.0"))
	var center: Vector3 = Vector3(space * float(cols - 1) * 0.5, 1.5, space * float(rows - 1) * 0.5)
	cam.position = center + Vector3(0, 0, 0) + Basis(Vector3.UP, deg_to_rad(yaw)) * Basis(Vector3.RIGHT, deg_to_rad(-35)) * Vector3(0, 0, 60)
	root.add_child(cam)
	cam.look_at(center)
	cam.far = 300.0
	for _i in 8:
		await process_frame
	root.get_texture().get_image().save_png(out_dir + "/" + out_name + ".png")
	print("[pack] ok ", out_name)
	quit()
