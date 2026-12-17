#!/usr/bin/env node
// E9 - Valida o catalogo de kits CC0 de cenario (data/art/scenery/packs.json) contra o disco e o assets/ASSET_MANIFEST.json.
// Confere: pasta + LICENSE.txt de cada pacote; pacote no manifest com licenca CC0-1.0; nº de modelos (.gltf/.glb) = campo `models` = entradas
// do manifest; texturas PNG <= max_texture_px (le o IHDR, sem decodificar); orcamento total de bytes dos pacotes <= committed_budget_mb;
// nenhum caminho `local_only` citado por dado/script versionado; .gitignore ignora assets/third_party/local_only/ e *.zip.
// Uso (raiz do repo): node tools/packs_check.mjs [--root <pasta>] [--json]       `checkPacks(root, err)` e chamada por tools/validate_content.mjs.
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const DEFAULT_ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");

function walk(dir, out = []) {
  if (!existsSync(dir)) return out;
  for (const n of readdirSync(dir)) {
    if (n.startsWith(".")) continue;
    const p = join(dir, n);
    if (statSync(p).isDirectory()) walk(p, out);
    else out.push(p);
  }
  return out;
}

/** Largura/altura de um PNG lendo so o cabecalho IHDR. */
export function pngSize(file) {
  const b = readFileSync(file).subarray(0, 24);
  if (b.length < 24 || b.readUInt32BE(0) !== 0x89504e47) return null;
  return [b.readUInt32BE(16), b.readUInt32BE(20)];
}

export function checkPacks(root = DEFAULT_ROOT, err = (m) => { throw new Error(m); }) {
  const stats = { packs: 0, models: 0, bytes_mb: 0, textures: 0, max_tex: 0 };
  const cat = join(root, "data", "art", "scenery", "packs.json");
  if (!existsSync(cat)) return stats;
  const doc = JSON.parse(readFileSync(cat, "utf8"));
  const mfPath = join(root, "assets", "ASSET_MANIFEST.json");
  const mf = existsSync(mfPath) ? JSON.parse(readFileSync(mfPath, "utf8")) : { packages: {}, assets: {} };
  let bytes = 0;
  const seen = new Set();
  for (const p of doc.packs ?? []) {
    stats.packs++;
    const where = `packs.json:${p.id}`;
    if (seen.has(p.id)) err(`${where}: id duplicado`);
    seen.add(p.id);
    for (const k of ["id", "name", "author", "license", "source", "models", "use"]) if (p[k] === undefined || p[k] === "") err(`${where}: campo '${k}' ausente`);
    if (p.license !== "CC0-1.0") err(`${where}: licenca '${p.license}' (so CC0-1.0 pode ser versionado; o resto vai para ${doc.local_only_dir})`);
    const dir = join(root, "assets", "third_party", p.id);
    if (!existsSync(dir)) { err(`${where}: pasta assets/third_party/${p.id} nao existe`); continue; }
    if (!existsSync(join(dir, "LICENSE.txt"))) err(`${where}: falta LICENSE.txt ao lado dos modelos`);
    const pk = mf.packages?.[p.id];
    if (!pk) err(`${where}: pacote ausente em ASSET_MANIFEST.json (rode tools/build_asset_manifest.py)`);
    else if (pk.license !== "CC0-1.0") err(`${where}: manifest diz licenca '${pk.license}'`);
    const files = walk(dir);
    const models = files.filter((f) => /\.(gltf|glb)$/i.test(f)).length;
    const inMf = Object.values(mf.assets ?? {}).filter((a) => a.package === p.id && a.category === "model").length;
    if (models !== p.models) err(`${where}: ${models} modelos no disco, packs.json diz ${p.models}`);
    if (inMf !== models) err(`${where}: ${inMf} modelos no manifest, ${models} no disco`);
    stats.models += models;
    for (const f of files) bytes += statSync(f).size;
    for (const f of files.filter((x) => x.toLowerCase().endsWith(".png"))) {
      const sz = pngSize(f);
      stats.textures++;
      if (!sz) { err(`${where}: PNG invalido ${f}`); continue; }
      stats.max_tex = Math.max(stats.max_tex, ...sz);
      if (Math.max(...sz) > (doc.max_texture_px ?? 1024)) err(`${where}: textura ${f.slice(root.length + 1)} ${sz.join("x")} acima de ${doc.max_texture_px} px`);
    }
    // glTF: toda imagem referenciada existe ao lado
    for (const f of files.filter((x) => x.endsWith(".gltf"))) {
      const g = JSON.parse(readFileSync(f, "utf8"));
      for (const im of g.images ?? []) if (im.uri && !existsSync(join(dirname(f), im.uri))) err(`${where}: ${f.slice(root.length + 1)} referencia imagem ausente ${im.uri}`);
      for (const b of g.buffers ?? []) if (b.uri && !b.uri.startsWith("data:") && !existsSync(join(dirname(f), b.uri))) err(`${where}: ${f.slice(root.length + 1)} referencia .bin ausente ${b.uri}`);
    }
  }
  stats.bytes_mb = Math.round((bytes / 1048576) * 10) / 10;
  if (stats.bytes_mb > (doc.committed_budget_mb ?? 60)) err(`packs.json: ${stats.bytes_mb} MB comitados acima do orcamento de ${doc.committed_budget_mb} MB`);
  // local-only: nunca citado em dado/script versionado
  const lo = (doc.local_only_dir ?? "assets/third_party/local_only/");
  for (const base of ["scripts", "data", "scenes", "shared"]) {
    for (const f of walk(join(root, base))) {
      if (!/\.(gd|json|tres|tscn)$/.test(f) || f.endsWith("packs.json")) continue;
      if (readFileSync(f, "utf8").includes(lo)) err(`${f.slice(root.length + 1)} cita ${lo} (pasta local-only nunca pode ser referenciada por conteudo versionado)`);
    }
  }
  if (Object.values(mf.assets ?? {}).some((a) => a.path.includes("local_only"))) err("ASSET_MANIFEST.json lista asset de local_only");
  const gi = existsSync(join(root, ".gitignore")) ? readFileSync(join(root, ".gitignore"), "utf8") : "";
  if (!gi.includes(lo)) err(`.gitignore nao ignora ${lo}`);
  if (!/^\*\.zip$/m.test(gi)) err(".gitignore nao ignora *.zip (os zips originais ficam em tools/)");
  return stats;
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  const argv = process.argv.slice(2);
  const ri = argv.indexOf("--root");
  const root = ri >= 0 ? resolve(argv[ri + 1]) : DEFAULT_ROOT;
  const errors = [];
  const st = checkPacks(root, (m) => errors.push(m));
  if (argv.includes("--json")) console.log(JSON.stringify({ stats: st, errors }, null, 2));
  else {
    console.log(`== Kits CC0 de cenario ==\n  pacotes: ${st.packs}; modelos: ${st.models}; texturas PNG: ${st.textures} (maior lado ${st.max_tex}); ${st.bytes_mb} MB`);
    for (const e of errors) console.log("  ERRO: " + e);
  }
  process.exit(errors.length ? 1 : 0);
}
