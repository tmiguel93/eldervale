#!/usr/bin/env node
// E8.5 - Auditoria de importacao dos modelos 3D (Node, sem dependencias).
// O importador "scene" do Godot 4.7 gera LOD (meshoptimizer) e malhas de sombra (shadow mesh) so se o .import do GLB/GLTF tiver
//   meshes/generate_lods=true  e  meshes/create_shadow_meshes=true      (opcional: meshes/light_baking=1)
// Esta ferramenta lista os modelos REALMENTE USADOS (assets/third_party/*.glb|gltf) e confere essas chaves nos .import.
// "Usado" = alvo de algum alias de assets/ASSET_MANIFEST.json (visual_scene: class.*, enemy.*, prop.*) OU referenciado por
//   id/alias/caminho em scripts/, data/, scenes/, shared/ OU citado pelo tema de cenario (scripts/scenery/scenery_theme.gd, analisado
//   estaticamente: constantes + `PREFIXO + "arq.glb"` + _n([...]) + _pines(a, b[, true])).
// Uso (raiz do repo):  node tools/import_audit.mjs [--root <pasta>] [--all] [--light-baking] [--fix] [--json]
//   --all            audita todos os modelos do manifest (nao so os usados)
//   --light-baking   exige tambem meshes/light_baking=1
//   --fix            reescreve SO essas chaves "meshes/..." nos .import faltantes (depois rode: godot --headless --path . --import)
// Codigo de saida: 0 = tudo certo (ou corrigido com --fix), 1 = ha .import faltando, 2 = uso invalido.
// `checkImports(root, err)` e exportada e chamada por tools/validate_content.mjs. Sem manifest na raiz, nao faz nada.
import { existsSync, readdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const DEFAULT_ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");
const MODEL_RE = /\.(glb|gltf)$/i;
const REQUIRED = { "meshes/generate_lods": "true", "meshes/create_shadow_meshes": "true" };
const LIGHT_BAKING = { "meshes/light_baking": "1" };

function walk(dir, exts, out = []) {
  if (!existsSync(dir)) return out;
  for (const n of readdirSync(dir)) {
    if (n.startsWith(".")) continue;
    const p = join(dir, n);
    const st = statSync(p);
    if (st.isDirectory()) walk(p, exts, out);
    else if (exts.some((e) => n.endsWith(e))) out.push(p);
  }
  return out;
}

/** Caminhos "assets/third_party/..." (relativos a raiz) que o tema de cenario cita; analise estatica de scenery_theme.gd. */
export function sceneryAssets(root) {
  const f = join(root, "scripts", "scenery", "scenery_theme.gd");
  if (!existsSync(f)) return [];
  const src = readFileSync(f, "utf8").split("\n").filter((l) => !l.trim().startsWith("#")).join("\n");
  const consts = {};
  for (const m of src.matchAll(/const\s+([A-Z_]+)\s*:\s*String\s*=\s*"res:\/\/([^"]+)"/g)) consts[m[1]] = m[2];
  const out = new Set();
  for (const m of src.matchAll(/\b([A-Z_]+)\s*\+\s*"([^"]+\.(?:glb|gltf))"/g)) if (consts[m[1]]) out.add(consts[m[1]] + m[2]);
  const nat = consts.NATURE;
  if (nat) {
    for (const m of src.matchAll(/\b_n\(\s*\[([^\]]*)\]\s*\)/g)) for (const n of m[1].matchAll(/"([^"]+)"/g)) out.add(`${nat}${n[1]}.glb`);
    for (const m of src.matchAll(/\b_pines\(\s*(\d+)\s*,\s*(\d+)\s*(?:,\s*(true|false))?\s*\)/g)) {
      for (let i = Number(m[1]); i <= Number(m[2]); i++) out.add(`${nat}${m[3] === "true" ? "PineTree_Snow_" : "PineTree_"}${i}.glb`);
    }
  }
  return [...out].sort();
}

/** Mapa de modelos do manifest: caminho relativo -> {id, package}; mais mapa alias -> caminho. */
function loadManifest(root) {
  const p = join(root, "assets", "ASSET_MANIFEST.json");
  if (!existsSync(p)) return null;
  const m = JSON.parse(readFileSync(p, "utf8"));
  const byPath = new Map();
  const byId = new Map();
  for (const [id, a] of Object.entries(m.assets ?? {})) {
    if (a.category === "model" && MODEL_RE.test(a.path)) { byPath.set(a.path, { id, package: a.package }); byId.set(id, a.path); }
  }
  const aliasPath = new Map();
  for (const [al, id] of Object.entries(m.aliases ?? {})) if (byId.has(id)) aliasPath.set(al, byId.get(id));
  return { byPath, byId, aliasPath };
}

/** Conjunto de modelos usados (caminhos relativos) e o motivo de cada um. */
export function usedModels(root, mf) {
  const used = new Map();
  const add = (p, why) => { if (mf.byPath.has(p) && !used.has(p)) used.set(p, why); else if (!mf.byPath.has(p) && MODEL_RE.test(p) && !used.has(p)) used.set(p, `${why} (FORA do manifest)`); };
  for (const [al, p] of mf.aliasPath) add(p, `alias ${al}`);
  const files = [...walk(join(root, "scripts"), [".gd"]), ...walk(join(root, "data"), [".json", ".tres"]), ...walk(join(root, "scenes"), [".tscn", ".tres"]), ...walk(join(root, "shared"), [".json"])];
  for (const f of files) {
    const rel = relative(root, f).replaceAll("\\", "/");
    if (rel === "scripts/scenery/scenery_theme.gd" || rel === "scripts/visual/asset_aliases.gd") continue;
    const text = readFileSync(f, "utf8").split("\n").filter((l) => !l.trim().startsWith("#")).join("\n");
    for (const m of text.matchAll(/res:\/\/(assets\/third_party\/[^"'\s)]+\.(?:glb|gltf))/gi)) if (!m[1].includes("...")) add(m[1], rel); // "..." = texto de mensagem, nao caminho
    for (const m of text.matchAll(/["']((?:class|enemy|prop)\.[a-z0-9_]+)["']/g)) if (mf.aliasPath.has(m[1])) add(mf.aliasPath.get(m[1]), rel);
    for (const m of text.matchAll(/["'](model\.[a-z0-9_.]+)["']/g)) if (mf.byId.has(m[1])) add(mf.byId.get(m[1]), rel);
  }
  for (const p of sceneryAssets(root)) add(p, "scenery_theme.gd");
  // E9: kits CC0 catalogados em data/art/scenery/packs.json (montagens por SceneryStructures, que compoe caminhos em runtime): todos os modelos contam como usados
  const cat = join(root, "data", "art", "scenery", "packs.json");
  if (existsSync(cat)) {
    const ids = new Set((JSON.parse(readFileSync(cat, "utf8")).packs ?? []).map((p) => p.id));
    for (const [p, info] of mf.byPath) if (ids.has(info.package)) add(p, "data/art/scenery/packs.json");
  }
  return used;
}

/** Valor de uma chave do bloco [params] de um .import (null se ausente). */
function param(text, key) {
  const m = new RegExp(`^${key.replace(/[/.]/g, "\\$&")}=(.*)$`, "m").exec(text);
  return m ? m[1].trim() : null;
}

/** Ajusta (ou insere logo apos meshes/ensure_tangents) uma chave do bloco [params]; so toca a linha da propria chave. */
function setParam(text, key, value) {
  const re = new RegExp(`^${key.replace(/[/.]/g, "\\$&")}=.*$`, "m");
  if (re.test(text)) return text.replace(re, `${key}=${value}`);
  const nl = text.includes("\r\n") ? "\r\n" : "\n";
  const anchor = /^meshes\/[^=\n]+=.*$/m.exec(text);
  if (anchor) return text.replace(anchor[0], `${anchor[0]}${nl}${key}=${value}`);
  return text.replace(/^\[params\]\s*$/m, (h) => `${h}${nl}${nl}${key}=${value}`);
}

/**
 * Audita os modelos. Devolve {total, used, ok, fixed, missing:[{path, why, problems}], noImport:[], lightBakingHistogram}.
 * opts: {all, lightBaking, fix}.
 */
export function auditImports(root, opts = {}) {
  const mf = loadManifest(root);
  if (!mf) return null;
  const used = usedModels(root, mf);
  const targets = opts.all ? [...mf.byPath.keys()].sort() : [...used.keys()].sort();
  const need = { ...REQUIRED, ...(opts.lightBaking ? LIGHT_BAKING : {}) };
  const res = { total: mf.byPath.size, used: used.size, audited: targets.length, ok: 0, fixed: 0, missing: [], noImport: [], lightBaking: {}, usedNotInManifest: [...used.entries()].filter(([, w]) => w.includes("FORA do manifest")).map(([p]) => p) };
  for (const rel of targets) {
    const ip = join(root, rel + ".import");
    if (!existsSync(ip)) { res.noImport.push(rel); continue; }
    let text = readFileSync(ip, "utf8");
    const lb = param(text, "meshes/light_baking") ?? "(ausente)";
    res.lightBaking[lb] = (res.lightBaking[lb] ?? 0) + 1;
    const problems = Object.entries(need).filter(([k, v]) => param(text, k) !== v).map(([k, v]) => `${k}=${param(text, k) ?? "(ausente)"} (esperado ${v})`);
    if (!problems.length) { res.ok++; continue; }
    if (opts.fix) {
      for (const [k, v] of Object.entries(need)) text = setParam(text, k, v);
      writeFileSync(ip, text);
      res.fixed++;
    }
    res.missing.push({ path: rel, why: used.get(rel) ?? "(todos)", problems });
  }
  return res;
}

/** Integracao com validate_content: um erro por modelo usado cujo .import nao gera LOD/shadow mesh (ou sem .import). */
export function checkImports(root, err) {
  const r = auditImports(root, {});
  if (!r) return {};
  for (const m of r.missing) err(`import: ${m.path}: ${m.problems.join(", ")} (usado por ${m.why}); rode node tools/import_audit.mjs --fix`);
  for (const p of r.noImport) err(`import: ${p}: sem .import (abra/importe o projeto no Godot)`);
  for (const p of r.usedNotInManifest) err(`import: ${p}: modelo usado fora do assets/ASSET_MANIFEST.json`);
  return { models_used: r.used, import_ok: r.ok };
}

if (import.meta.url === pathToFileURL(process.argv[1] ?? "").href) {
  const argv = process.argv.slice(2);
  const ri = argv.indexOf("--root");
  const root = ri >= 0 ? resolve(argv[ri + 1] ?? "") : DEFAULT_ROOT;
  if ((ri >= 0 && (!argv[ri + 1] || !existsSync(root))) || argv.some((a) => a.startsWith("--") && !["--root", "--all", "--light-baking", "--fix", "--json"].includes(a))) {
    console.error("uso: node tools/import_audit.mjs [--root <pasta>] [--all] [--light-baking] [--fix] [--json]");
    process.exit(2);
  }
  const r = auditImports(root, { all: argv.includes("--all"), lightBaking: argv.includes("--light-baking"), fix: argv.includes("--fix") });
  if (!r) { console.error("assets/ASSET_MANIFEST.json ausente em " + root); process.exit(2); }
  const bad = r.missing.length + r.noImport.length + r.usedNotInManifest.length;
  if (argv.includes("--json")) console.log(JSON.stringify(r, null, 2));
  else {
    console.log("== Auditoria de importacao (LOD / shadow mesh) ==");
    console.log(`  modelos no manifest: ${r.total}; usados: ${r.used}; auditados: ${r.audited}`);
    console.log(`  ja corretos: ${r.ok}; ${argv.includes("--fix") ? "corrigidos" : "faltando"}: ${argv.includes("--fix") ? r.fixed : r.missing.length}; sem .import: ${r.noImport.length}; usados fora do manifest: ${r.usedNotInManifest.length}`);
    console.log(`  meshes/light_baking nos auditados: ${JSON.stringify(r.lightBaking)}`);
    for (const m of r.missing) console.log(`  - ${m.path} (${m.why}): ${m.problems.join(", ")}`);
    for (const p of r.noImport) console.log(`  - ${p}: sem .import`);
    for (const p of r.usedNotInManifest) console.log(`  - ${p}: fora do manifest`);
  }
  process.exit(argv.includes("--fix") ? (r.noImport.length + r.usedNotInManifest.length ? 1 : 0) : bad ? 1 : 0);
}
