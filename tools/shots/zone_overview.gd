extends SceneTree
## E9 (dev): vista aerea ortogonal de uma zona decorada, sem camera isometrica do jogo (para conferir o vilarejo inteiro).
## Uso: SHOT_DIR=<pasta> xvfb-run godot --path . --rendering-driver opengl3 --resolution 1280x720 --script res://tools/shots/zone_overview.gd -- \
##   --shot nome,zona,cx,cz,tamanho[,yaw,pitch] [--quality medium] [--shot ...]
var world: ClientWorld

func _initialize() -> void:
	_run.call_deferred()

func _run() -> void:
	var args: PackedStringArray = OS.get_cmdline_user_args()
	var shots: Array = []
	var i: int = 0
	while i < args.size():
		if args[i] == "--shot" and i + 1 < args.size():
			shots.append(args[i + 1].split(","))
			i += 1
		i += 1
	QualitySettings.current = QualitySettings.resolve_startup(args)
	world = ClientWorld.new()
	root.add_child(world)
	var cam: Camera3D = Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.far = 600.0
	root.add_child(cam)
	for _k: int in 3:
		await process_frame
	var out_dir: String = OS.get_environment("SHOT_DIR")
	for s: PackedStringArray in shots:
		world.zone_id = ""
		world.show_zone(s[1])
		var c: Vector3 = Vector3(s[2].to_float(), 0.0, s[3].to_float())
		cam.size = s[4].to_float()
		var yaw: float = s[5].to_float() if s.size() > 5 else 45.0
		var pitch: float = s[6].to_float() if s.size() > 6 else 50.0
		cam.global_transform = Transform3D(Basis(Vector3.UP, deg_to_rad(yaw)) * Basis(Vector3.RIGHT, deg_to_rad(-pitch)), c + (Basis(Vector3.UP, deg_to_rad(yaw)) * Basis(Vector3.RIGHT, deg_to_rad(-pitch))) * Vector3(0, 0, 45))
		for _j: int in 30:
			world.scenery_env.update(0.1, c)
			await process_frame
		for _j2: int in 4:
			await process_frame
		root.get_texture().get_image().save_png(out_dir + "/" + s[0] + ".png")
		print("[ov] shot ", s[0], " draws=", int(Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME)), " prims=", int(Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME)))
	quit()
