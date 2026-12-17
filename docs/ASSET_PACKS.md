# Kits de cenario CC0 (E9)

Fonte: `data/art/scenery/packs.json` (catalogo), `assets/ASSET_MANIFEST.json` (licenca), `docs/ASSET_CREDITS.md` (atribuicao).

## Pacotes versionados (44 MB, orcamento 60 MB)
| Pasta | Modelos | Uso |
|---|---|---|
| `assets/third_party/quaternius_village_megakit/` | 52 | casas modulares, cercas, carroca, calcada |
| `assets/third_party/quaternius_fantasy_props_megakit/` | 57 | barracas, barris, caixas, mesas, tochas, bigorna |
| `assets/third_party/loafbrr_mines_caves/` | 62 | mina/caverna (showcase) |
| `assets/third_party/loafbrr_dungeon_tiles/` | 21 | masmorra (showcase) |

## Pipeline
- `python3 -I tools/import_scenery_packs.py --village <glTF dir> --props <glTF dir> [--dry]`
- `python3 -I tools/import_modular_sets.py --mines <glb> --mines-tex <Textures> --dungeon <gltf> [--dry]`
- `python3 tools/build_asset_manifest.py` regenera o manifest; depois `godot --headless --path . --import` e versionar os `.import` (LOD + shadow mesh ligados).
- Validacao: `node tools/validate_content.mjs` (inclui `tools/packs_check.mjs`) e `node tools/import_audit.mjs`.
- Aviso: arquivos `.blend` no projeto (ex.: `quaternius_bestiary`) abortam o `--import` headless sem Blender; contorno temporario: `[filesystem] import/blender/enabled=false` em `project.godot` (nao versionado).

## Estruturas e camadas
- `scripts/scenery/scenery_structures.gd` (`SceneryStructures`): catalogo de estruturas montadas por pecas (house_*, stall_market*, camp, smithy_yard, farm_yard, fence_run, cart_stop, mine_*, cave_face, dungeon_*, street_x/z). Parede modular 2 m x 3.12 m; fachada em +z.
- `scripts/scenery/scenery_layers.gd` (`SceneryLayers`): camada por zona (hub, wild, ruins) + `showcase("mines"|"dungeon")`.
- `SceneryPlan.build_layered(zone, theme, density, npcs)`: aplica a camada sobre `SceneryPlan.build` (inalterado; digests dourados preservados). A limpeza do plano base usa sempre as estruturas da densidade maxima, para Baixa continuar subconjunto de Alta.
- Regra de camera: estrutura alta (>3 m) que sombreia a area de jogo (`casts_view_shadow_on`) e descartada.
- Decoracao apenas: sem colisao; fisica/servidor/JSON de zona inalterados.

## Greenwood
- Hub: 18 casas em anel externo, 6 barracas de mercado, ferraria, fazenda, carroca, acampamento com fogueira, ruas de calcada N/O, barris/caixas/baldes/bancos/sacos nas bordas de caminho, tochas de mercado.
- Wild: acampamento, parada de carroca, fazenda. Ruins: scatter de ruinas (caixotes).
- Mina/masmorra: modelos catalogados + `tools/shots/run_pack.sh --showcase mines|dungeon` (nao ha zona de mina).

## Somente local
Veja `docs/ASSET_CREDITS.md` (pacotes de licenca desconhecida e musica AlkaKrab); ficam em `assets/third_party/local_only/` (gitignorado).

## Testes
`tests/e8_scenery/test_e9_packs.gd`. Screenshots: `tools/shots/run_pack.sh`, `tools/shots/run_overview.sh`.
