extends RefCounted
## E8.5: SceneryNoise (FastNoiseLite deterministico) e a modulacao opcional de densidade no SceneryPlan.

const H = preload("res://tests/e8_scenery/e8s_helpers.gd")
## Planos do tema SEM nenhum bloco `noise`, densidade 1.0: valores medidos antes do E8.5 (tamanho = scenery_stats Alto da epoca). Garantem
## que regra sem `noise` continua identica ao comportamento anterior.
const GOLDEN: Dictionary = {
	"zone_hub": {"size": 2087, "digest": 3365783666},
	"zone_wild": {"size": 2655, "digest": 717507653},
	"zone_ruins": {"size": 786, "digest": 3019832382},
}


func run(ctx: Variant) -> void:
	_schema(ctx)
	_field(ctx)
	_plan_backward_compat(ctx)
	_plan_thresholds(ctx)
	_plan_clustering(ctx)
	_themes(ctx)


static func _strip(theme: Dictionary) -> Dictionary:
	var c: Dictionary = theme.duplicate(true)
	for rule: Dictionary in c["scatter"]:
		rule.erase("noise")
	return c


static func _with_noise(theme: Dictionary, rule_id: String, cfg: Dictionary) -> Dictionary:
	var c: Dictionary = _strip(theme)
	for rule: Dictionary in c["scatter"]:
		if String(rule["id"]) == rule_id:
			rule["noise"] = cfg
	return c


static func _count(plan: Array[Dictionary], rule_id: String) -> int:
	var n: int = 0
	for p: Dictionary in plan:
		if String(p["rule"]) == rule_id:
			n += 1
	return n


func _schema(ctx: Variant) -> void:
	ctx.check(SceneryNoise.validate({"freq": 0.05, "threshold": 0.4}).is_empty(), "noise minimo valido")
	ctx.check(SceneryNoise.validate({"freq": 0.05, "threshold": 0.4, "octaves": 3, "type": "perlin", "invert": true, "salt": "x"}).is_empty(), "noise completo valido")
	var bad: Array = [
		{}, {"freq": 0.05}, {"threshold": 0.4},                                        # obrigatorios
		{"freq": 0.0, "threshold": 0.4}, {"freq": -1.0, "threshold": 0.4}, {"freq": 9.0, "threshold": 0.4}, {"freq": "a", "threshold": 0.4},
		{"freq": 0.05, "threshold": -0.1}, {"freq": 0.05, "threshold": 1.5}, {"freq": 0.05, "threshold": NAN}, {"freq": 0.05, "threshold": "x"},
		{"freq": 0.05, "threshold": 0.4, "octaves": 0}, {"freq": 0.05, "threshold": 0.4, "octaves": 5}, {"freq": 0.05, "threshold": 0.4, "octaves": 2.5},
		{"freq": 0.05, "threshold": 0.4, "type": "cellular"}, {"freq": 0.05, "threshold": 0.4, "invert": 1}, {"freq": 0.05, "threshold": 0.4, "salt": 3},
		{"freq": 0.05, "threshold": 0.4, "extra": true},                                # chave desconhecida
	]
	var rejected: int = 0
	for b: Dictionary in bad:
		if not SceneryNoise.validate(b).is_empty() and SceneryNoise.make("zone_hub", "r", b) == null:
			rejected += 1
	ctx.check(rejected == bad.size(), "esquema invalido rejeitado por validate e make (%d/%d)" % [rejected, bad.size()])
	ctx.check(not SceneryNoise.validate("texto").is_empty() and not SceneryNoise.validate(null).is_empty(), "noise nao-Dictionary rejeitado")
	# bloco invalido no tema: o plano nao quebra e a regra volta a ser nao modulada (aviso, nao excecao)
	var th: Dictionary = _with_noise(SceneryTheme.for_zone("zone_hub"), "flowers", {"freq": -1.0, "threshold": 0.4})
	ctx.check(not SceneryPlan.validate_theme(th).is_empty(), "validate_theme aponta o bloco invalido")
	var z: ZoneDef = H.zone("zone_hub")
	ctx.check(_count(SceneryPlan.build(z, th, 1.0), "flowers") == _count(SceneryPlan.build(z, _strip(th), 1.0), "flowers"), "bloco invalido = regra sem modulacao")


func _field(ctx: Variant) -> void:
	var cfg: Dictionary = {"freq": 0.05, "threshold": 0.4}
	var a: SceneryNoise = SceneryNoise.make("zone_wild", "forest", cfg)
	var b: SceneryNoise = SceneryNoise.make("zone_wild", "forest", cfg)
	var other_zone: SceneryNoise = SceneryNoise.make("zone_hub", "forest", cfg)
	var other_rule: SceneryNoise = SceneryNoise.make("zone_wild", "dead_trees", cfg)
	var salted: SceneryNoise = SceneryNoise.make("zone_wild", "forest", {"freq": 0.05, "threshold": 0.4, "salt": "s"})
	ctx.check(a != null and b != null and other_zone != null and other_rule != null and salted != null, "campos criados")
	ctx.check(SceneryNoise.seed_for("zone_wild", "forest") == SceneryNoise.seed_for("zone_wild", "forest") and SceneryNoise.seed_for("zone_wild", "forest") >= 0, "seed estavel e nao negativa")
	var same: bool = true
	var diff_zone: bool = false
	var diff_rule: bool = false
	var diff_salt: bool = false
	var lo: float = 1.0
	var hi: float = 0.0
	var inside: int = 0
	var total: int = 0
	for ix: int in 40:
		for iz: int in 40:
			var x: float = 120.0 + float(ix) * 3.7
			var zz: float = -80.0 + float(iz) * 4.1
			var va: float = a.value01(x, zz)
			same = same and va == b.value01(x, zz)
			diff_zone = diff_zone or va != other_zone.value01(x, zz)
			diff_rule = diff_rule or va != other_rule.value01(x, zz)
			diff_salt = diff_salt or va != salted.value01(x, zz)
			lo = minf(lo, va)
			hi = maxf(hi, va)
			total += 1
			if a.accepts(x, zz):
				inside += 1
	ctx.check(same, "mesmo (zona, regra, config): mesmos valores (1600 amostras)")
	ctx.check(diff_zone and diff_rule and diff_salt, "zona, regra e sal mudam o campo")
	ctx.check(lo >= 0.0 and hi <= 1.0 and hi - lo > 0.3, "valor01 em [0,1] e com variacao (%.2f..%.2f)" % [lo, hi])
	var frac: float = float(inside) / float(total)
	ctx.check(frac > 0.5 and frac < 0.98, "limiar 0.4 aceita parte da area (%.2f)" % frac)
	var inv: SceneryNoise = SceneryNoise.make("zone_wild", "forest", {"freq": 0.05, "threshold": 0.4, "invert": true})
	var overlap: int = 0
	var inv_acc: int = 0
	for ix: int in 40:
		for iz: int in 40:
			var x2: float = 120.0 + float(ix) * 3.7
			var z2: float = -80.0 + float(iz) * 4.1
			if inv.accepts(x2, z2):
				inv_acc += 1
				if a.accepts(x2, z2):
					overlap += 1
	ctx.check(inv_acc > 0 and overlap < inv_acc, "invert aceita a regiao complementar (%d aceitos, %d em comum)" % [inv_acc, overlap])
	ctx.check(SceneryNoise.make("zone_wild", "r", {"freq": 0.05, "threshold": 0.0}).accepts(1.0, 2.0), "limiar 0 aceita tudo")
	ctx.check(not SceneryNoise.make("zone_wild", "r", {"freq": 0.05, "threshold": 1.0}).accepts(1.0, 2.0), "limiar 1 rejeita tudo")


func _plan_backward_compat(ctx: Variant) -> void:
	for zid: String in SceneryTheme.zone_ids():
		var z: ZoneDef = H.zone(zid)
		var plain: Array[Dictionary] = SceneryPlan.build(z, _strip(SceneryTheme.for_zone(zid)), 1.0)
		var g: Dictionary = GOLDEN[zid]
		ctx.check(plain.size() == int(g["size"]) and SceneryPlan.digest(plain) == int(g["digest"]), "%s: tema sem `noise` = plano de antes do E8.5 (%d, %d)" % [zid, plain.size(), SceneryPlan.digest(plain)])
		# regras vizinhas nao mudam: so as regras com `noise` diferem do plano sem ruido
		var th: Dictionary = SceneryTheme.for_zone(zid)
		var noisy: Array[Dictionary] = SceneryPlan.build(z, th, 1.0)
		var with_noise_rules: Dictionary = {}
		for rule: Dictionary in th["scatter"]:
			if rule.has("noise"):
				with_noise_rules[String(rule["id"])] = true
		var a_keys: Dictionary = {}
		for p: Dictionary in plain:
			if not with_noise_rules.has(String(p["rule"])):
				a_keys["%s|%.3f|%.3f" % [p["rule"], (p["pos"] as Vector3).x, (p["pos"] as Vector3).z]] = true
		var b_keys: Dictionary = {}
		for p2: Dictionary in noisy:
			if not with_noise_rules.has(String(p2["rule"])):
				b_keys["%s|%.3f|%.3f" % [p2["rule"], (p2["pos"] as Vector3).x, (p2["pos"] as Vector3).z]] = true
		ctx.check(a_keys.size() == b_keys.size() and a_keys.keys() == b_keys.keys(), "%s: regras sem `noise` intactas pelas vizinhas (%d)" % [zid, a_keys.size()])
		# plano com ruido continua deterministico
		ctx.check(SceneryPlan.digest(noisy) == SceneryPlan.digest(SceneryPlan.build(z, th, 1.0)), "%s: plano com ruido e deterministico" % zid)


func _plan_thresholds(ctx: Variant) -> void:
	var z: ZoneDef = H.zone("zone_wild")
	var base: Dictionary = SceneryTheme.for_zone("zone_wild")
	var plain: Array[Dictionary] = SceneryPlan.build(z, _strip(base), 1.0)
	var t0: Array[Dictionary] = SceneryPlan.build(z, _with_noise(base, "forest", {"freq": 0.05, "threshold": 0.0}), 1.0)
	ctx.check(t0.size() == plain.size() and SceneryPlan.digest(t0) == SceneryPlan.digest(plain), "limiar 0: plano identico ao sem `noise`")
	var t1: Array[Dictionary] = SceneryPlan.build(z, _with_noise(base, "forest", {"freq": 0.05, "threshold": 1.0}), 1.0)
	ctx.check(_count(t1, "forest") == 0 and t1.size() == plain.size() - _count(plain, "forest"), "limiar 1: a regra some (0 de %d) e as outras ficam" % _count(plain, "forest"))
	# todo ponto aceito passa pelo campo; nenhum fora do campo foi aceito
	var cfg: Dictionary = {"freq": 0.05, "threshold": 0.55}
	var mid: Array[Dictionary] = SceneryPlan.build(z, _with_noise(base, "forest", cfg), 1.0)
	var field: SceneryNoise = SceneryNoise.make(z.id, "forest", cfg)
	var viol: int = 0
	for p: Dictionary in mid:
		if String(p["rule"]) == "forest" and not field.accepts((p["pos"] as Vector3).x, (p["pos"] as Vector3).z):
			viol += 1
	ctx.check(viol == 0 and _count(mid, "forest") > 0, "limiar 0.55: todos os pontos aceitos passam no campo (%d na regra)" % _count(mid, "forest"))
	ctx.check(_count(mid, "forest") <= _count(plain, "forest"), "ruido nunca aumenta a contagem da regra")
	# a densidade (rank) continua aninhada com ruido
	var low: Array[Dictionary] = SceneryPlan.build(z, _with_noise(base, "forest", cfg), 0.35)
	var keys: Dictionary = {}
	for p2: Dictionary in mid:
		keys["%s|%.3f|%.3f" % [p2["rule"], (p2["pos"] as Vector3).x, (p2["pos"] as Vector3).z]] = true
	var nested: bool = true
	for p3: Dictionary in low:
		nested = nested and keys.has("%s|%.3f|%.3f" % [p3["rule"], (p3["pos"] as Vector3).x, (p3["pos"] as Vector3).z])
	ctx.check(nested and low.size() < mid.size(), "Baixa continua subconjunto de Alta com ruido")


func _plan_clustering(ctx: Variant) -> void:
	# aglomerados: com o mesmo numero de itens, a media do campo nos pontos aceitos sobe e ha clareiras (celulas de 10 m vazias)
	var z: ZoneDef = H.zone("zone_wild")
	var base: Dictionary = SceneryTheme.for_zone("zone_wild")
	var cfg: Dictionary = {"freq": 0.045, "threshold": 0.5}
	var plain: Array[Dictionary] = SceneryPlan.build(z, _strip(base), 1.0)
	var noisy: Array[Dictionary] = SceneryPlan.build(z, _with_noise(base, "forest", cfg), 1.0)
	var field: SceneryNoise = SceneryNoise.make(z.id, "forest", cfg)
	var m_plain: float = 0.0
	var m_noisy: float = 0.0
	var n_plain: int = 0
	var n_noisy: int = 0
	var cells_plain: Dictionary = {}
	var cells_noisy: Dictionary = {}
	for p: Dictionary in plain:
		if String(p["rule"]) == "forest":
			var v: Vector3 = p["pos"]
			m_plain += field.value01(v.x, v.z)
			n_plain += 1
			cells_plain[Vector2i(int(floor(v.x / 10.0)), int(floor(v.z / 10.0)))] = true
	for p2: Dictionary in noisy:
		if String(p2["rule"]) == "forest":
			var v2: Vector3 = p2["pos"]
			m_noisy += field.value01(v2.x, v2.z)
			n_noisy += 1
			cells_noisy[Vector2i(int(floor(v2.x / 10.0)), int(floor(v2.z / 10.0)))] = true
	ctx.check(n_plain > 0 and n_noisy > 0, "floresta existe com e sem ruido (%d / %d)" % [n_plain, n_noisy])
	ctx.check(m_noisy / float(n_noisy) > m_plain / float(n_plain) + 0.05, "aglomerados: campo medio %.2f -> %.2f" % [m_plain / float(n_plain), m_noisy / float(n_noisy)])
	ctx.check(cells_noisy.size() < cells_plain.size(), "clareiras: celulas de 10 m ocupadas %d -> %d" % [cells_plain.size(), cells_noisy.size()])


func _themes(ctx: Variant) -> void:
	var total: int = 0
	for zid: String in SceneryTheme.zone_ids():
		var th: Dictionary = SceneryTheme.for_zone(zid)
		ctx.check(SceneryPlan.validate_theme(th).is_empty(), "%s: blocos `noise` do tema validos" % zid)
		for rule: Dictionary in th["scatter"]:
			if rule.has("noise"):
				total += 1
				ctx.check(float((rule["noise"] as Dictionary)["threshold"]) <= 0.5, "%s/%s: limiar conservador (<= 0.5)" % [zid, rule["id"]])
	var wild: Dictionary = {}
	for rule: Dictionary in SceneryTheme.for_zone("zone_wild")["scatter"]:
		if rule.has("noise"):
			wild[String(rule["id"])] = true
	ctx.check(wild.has("forest") and wild.has("dead_trees") and wild.has("outer_rocks"), "Mata Selvagem: arvores e pedras usam ruido")
	var hub_noise: int = 0
	for rule2: Dictionary in SceneryTheme.for_zone("zone_hub")["scatter"]:
		if rule2.has("noise"):
			hub_noise += 1
	ctx.check(hub_noise >= 1 and total >= 4, "hub tem scatter com ruido (%d), total %d" % [hub_noise, total])
