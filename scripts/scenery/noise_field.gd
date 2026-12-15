class_name SceneryNoise
extends RefCounted
## E8.5: campo de ruido DETERMINISTICO (FastNoiseLite embutido no Godot) para modular a densidade do espalhamento do cenario
## (aglomerados e clareiras). Seed = FNV-1a de "zona|noise:<regra>[:salt]" (a mesma funcao que o SceneryPlan usa nos RNGs), entao a mesma
## zona + regra gera sempre o mesmo campo. Puro e SO CLIENTE: nao carrega arte, nao cria nos, nao toca fisica nem protocolo.
##
## Bloco `noise` de uma regra de scatter (scenery_theme.gd), todas as chaves exceto `freq` e `threshold` opcionais:
##   freq: float > 0      frequencia em ciclos por metro (0.05 = aglomerados de ~20 m).
##   threshold: float [0,1]  o ponto e aceito se valor01(x, z) > threshold. 0 = aceita tudo (identico a sem bloco); 1 = rejeita tudo.
##   octaves: int 1..4    (padrao 2)
##   type: "simplex" | "perlin" | "value"   (padrao "simplex")
##   invert: bool         (padrao false) aceita onde o campo e BAIXO (clareiras em vez de aglomerados)
##   salt: String         (padrao "") separa campos de regras que queiram o mesmo seed-base
## O valor01 e o FastNoiseLite normalizado de [-1,1] para [0,1]; a media fica perto de 0.5, entao threshold 0.4 descarta ~20-25% da area.

const ALLOWED_KEYS: PackedStringArray = ["freq", "threshold", "octaves", "type", "invert", "salt"]
const TYPES: PackedStringArray = ["simplex", "perlin", "value"]
const FREQ_MAX: float = 2.0

var freq: float = 0.05
var threshold: float = 0.0
var invert: bool = false
var _noise: FastNoiseLite = null


## Erros de esquema do bloco `noise` ([] = valido). Nunca lanca; usado por make(), pelos testes e por SceneryPlan.
static func validate(cfg: Variant) -> PackedStringArray:
	var errs: PackedStringArray = PackedStringArray()
	if typeof(cfg) != TYPE_DICTIONARY:
		errs.append("noise deve ser um Dictionary")
		return errs
	var d: Dictionary = cfg as Dictionary
	for k: Variant in d:
		if typeof(k) != TYPE_STRING or not ALLOWED_KEYS.has(String(k)):
			errs.append("chave desconhecida em noise: %s" % str(k))
	for req: String in ["freq", "threshold"]:
		if not d.has(req):
			errs.append("noise.%s e obrigatorio" % req)
	if d.has("freq"):
		if not _is_number(d["freq"]) or not (float(d["freq"]) > 0.0 and float(d["freq"]) <= FREQ_MAX):
			errs.append("noise.freq deve ser numero em (0, %.1f]" % FREQ_MAX)
	if d.has("threshold"):
		if not _is_number(d["threshold"]) or not is_finite(float(d["threshold"])) or float(d["threshold"]) < 0.0 or float(d["threshold"]) > 1.0:
			errs.append("noise.threshold deve ser numero em [0, 1]")
	if d.has("octaves"):
		if typeof(d["octaves"]) != TYPE_INT or int(d["octaves"]) < 1 or int(d["octaves"]) > 4:
			errs.append("noise.octaves deve ser inteiro em [1, 4]")
	if d.has("type"):
		if typeof(d["type"]) != TYPE_STRING or not TYPES.has(String(d["type"])):
			errs.append("noise.type deve ser um de %s" % ", ".join(TYPES))
	if d.has("invert") and typeof(d["invert"]) != TYPE_BOOL:
		errs.append("noise.invert deve ser bool")
	if d.has("salt") and typeof(d["salt"]) != TYPE_STRING:
		errs.append("noise.salt deve ser String")
	return errs


static func _is_number(v: Variant) -> bool:
	return typeof(v) == TYPE_INT or typeof(v) == TYPE_FLOAT


## Seed do campo (32 bits positivos). Mesma formula do SceneryPlan._rng, com o prefixo "noise:".
static func seed_for(zone_id: String, rule_id: String, salt: String = "") -> int:
	return SceneryPlan.seed_for(zone_id, "noise:%s:%s" % [rule_id, salt]) & 0x7FFFFFFF


## Cria o campo de uma regra; null se o bloco e invalido (nao ha fallback silencioso: quem chama decide).
static func make(zone_id: String, rule_id: String, cfg: Dictionary) -> SceneryNoise:
	if not validate(cfg).is_empty():
		return null
	var n: SceneryNoise = SceneryNoise.new()
	n.freq = float(cfg["freq"])
	n.threshold = float(cfg["threshold"])
	n.invert = bool(cfg.get("invert", false))
	var f: FastNoiseLite = FastNoiseLite.new()
	match String(cfg.get("type", "simplex")):
		"perlin": f.noise_type = FastNoiseLite.TYPE_PERLIN
		"value": f.noise_type = FastNoiseLite.TYPE_VALUE
		_: f.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	f.seed = seed_for(zone_id, rule_id, String(cfg.get("salt", "")))
	f.frequency = n.freq
	f.fractal_type = FastNoiseLite.FRACTAL_FBM
	f.fractal_octaves = int(cfg.get("octaves", 2))
	n._noise = f
	return n


## Campo em [0,1] no ponto do plano XZ do mundo.
func value01(x: float, z: float) -> float:
	return clampf(_noise.get_noise_2d(x, z) * 0.5 + 0.5, 0.0, 1.0)


## True se o ponto passa o limiar. threshold <= 0 aceita tudo; >= 1 rejeita tudo (sem depender de igualdade em ponto flutuante).
func accepts(x: float, z: float) -> bool:
	if threshold <= 0.0:
		return true
	if threshold >= 1.0:
		return false
	var v: float = value01(x, z)
	return (v < 1.0 - threshold) if invert else (v > threshold)
