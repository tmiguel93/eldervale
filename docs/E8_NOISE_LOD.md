# E8.5 - Ruido no cenario, auditoria de import/LOD e spikes (Jolt, NavMesh)

Tudo aqui e **so cliente / ferramentas**: protocolo, servidor, `project.godot` e `export_presets.cfg` nao foram tocados. Nenhuma dependencia nova (so recursos embutidos no Godot 4.7.2: FastNoiseLite, meshoptimizer no importador, Recast no NavigationServer3D, Jolt).

## 1. Ruido deterministico no espalhamento (`SceneryNoise`)
- `scripts/scenery/noise_field.gd` (`class_name SceneryNoise`): envolve `FastNoiseLite` (simplex suave, fbm). Seed = FNV-1a de `"zona|noise:<regra>:<sal>"` (mesma funcao do `SceneryPlan._rng`), entao mesma zona + regra = mesmo campo em qualquer maquina.
- Uso: uma regra de `scatter` em `scenery_theme.gd` pode declarar `"noise": {"freq": 0.05, "threshold": 0.4}` (+ opcionais `octaves` 1..4, `type` simplex|perlin|value, `invert`, `salt`). O ponto so e aceito se `valor01(x, z) > threshold` (`invert`: `< 1 - threshold`, clareiras). `threshold <= 0` aceita tudo; `>= 1` rejeita tudo. `valor01` e o FastNoiseLite normalizado de [-1,1] para [0,1] (media perto de 0.5).
- Integracao em `SceneryPlan._scatter`: o teste de ruido vem **depois** de todos os sorteios do RNG, entao uma regra sem `noise` gera exatamente a lista de antes (o plano do tema sem nenhum `noise` reproduz os valores anteriores: hub 2087 / selva 2655 / ruinas 786 colocacoes em densidade 1.0, digests travados no teste). Pontos rejeitados gastam tentativas; a contagem alvo normalmente e atingida de qualquer forma, entao o efeito e **agrupar** (aglomerados e clareiras), nao remover (contagens por regra ficaram iguais nas regras ativadas).
- Esquema: `SceneryNoise.validate(cfg)` (erros em texto; chave desconhecida, tipo/faixa errados, obrigatorios `freq` e `threshold`) e `SceneryPlan.validate_theme(theme)`. Bloco invalido no tema = aviso + regra sem modulacao (nunca quebra o jogo); `make()` devolve `null`. `tools/validate_content.mjs` nao valida o tema de cenario (ele e GDScript), entao a validacao esta em `tests/e8_scenery/test_e8s_noise.gd`.
- Regras com ruido (valores conservadores, limiar <= 0.45):

| Zona | Regra | freq | threshold |
|---|---|---|---|
| Vila | `flowers` (interna) | 0.09 | 0.45 |
| Vila | `forest` (anel externo) | 0.04 | 0.30 |
| Mata Selvagem | `forest` | 0.045 | 0.35 |
| Mata Selvagem | `dead_trees` | 0.06 | 0.45 |
| Mata Selvagem | `outer_rocks` | 0.05 | 0.42 |
| Mata Selvagem | `stumps` (interna) | 0.07 | 0.40 |

- Variacao de tom do chao pelo mesmo campo: **nao feita** (o shader de chao usa ruido de valor proprio por pixel; passar o campo do FastNoiseLite exigiria uma textura extra amostrada por pixel, contra a regra de "sem custo por pixel relevante").
- Orcamento Medio (`tools/scenery_stats.gd`, `run_lab.sh` zoom 1.0 = jogo): sem mudanca material. Antes -> depois: vila 335 -> 334 draws / 70960 -> 70657 primitivas; selva 219 -> 223 draws / 55367 -> 57515. Estatico Medio: vila 338/338 MultiMeshes (1542 -> 1536 instancias), selva 490/490 (1948 -> 1954). Todos <= 500 draws e <= 100 mil primitivas em zoom 1.0. Em zoom 2.6 (camera afastada, fora do jogo): selva 445 draws / 76.7 mil -> 78.6 mil prim.; vila 669 -> 671 draws (ja acima de 500 antes da mudanca; nao e o enquadramento do jogo).
- Testes: `tests/e8_scenery/test_e8s_noise.gd` (+43 checks; os 209 antigos ficam intactos, total 252): esquema valido/invalido, determinismo, sal/zona/regra mudam o campo, `invert`, limiar 0 (identico a sem bloco) e 1 (regra some), tema sem `noise` = plano de antes (golden), regras vizinhas intactas, todo ponto aceito passa no campo, densidade (rank) continua aninhada, aglomerados (campo medio sobe) e clareiras (menos celulas de 10 m ocupadas), temas validos.
- Imagem: `docs/img/e8_5_noise_before_after.png` (ANTES a esquerda, DEPOIS a direita; cantos da vila e da selva com a floresta externa). O efeito e sutil por desenho (limiares conservadores): arranjos diferentes, aglomerados e pequenas clareiras, sem buracos na borda.

## 2. Auditoria de import / LOD (`tools/import_audit.mjs`)
O importador de cena do Godot so gera LODs (meshoptimizer) e malhas de sombra se o `.import` tiver `meshes/generate_lods=true` e `meshes/create_shadow_meshes=true`.
- `node tools/import_audit.mjs [--all] [--light-baking] [--fix] [--json] [--root <pasta>]`. "Usado" = alvo de alias do `assets/ASSET_MANIFEST.json` (class.*, enemy.*, prop.*), referenciado em `scripts/`, `data/`, `scenes/`, `shared/` (alias, id `model.*` ou caminho `res://assets/third_party/...`) ou citado por `scenery_theme.gd` (analise estatica; conferida contra `SceneryTheme.all_assets()`: 108 = 108, sem diferenca). `--fix` so reescreve/insere as chaves `meshes/...` faltantes.
- `tools/validate_content.mjs` chama `checkImports` (erro por modelo usado sem as chaves, sem `.import` ou fora do manifest).
- **Resultado real**: 612 modelos no manifest; **128 usados**; 128 ja corretos, **0 corrigidos**, 0 sem `.import`, 0 fora do manifest. `--all`: 612/612 corretos. `meshes/light_baking=1` em todos. Nenhum `.import` foi alterado (portanto nao foi preciso reimportar; `--import` e carga foram verificados mesmo assim).
- Prova de que o importador realmente gerou LOD/sombra (sonda headless carregando o `.scn` importado): `PineTree_1.glb` 1 sombra / 2 de 2 superficies com LOD; `Rock_Moss_1.glb` 1 / 1 de 2; `House_1.glb` 1 / 8 de 9; `Barbarian.glb` (esqueleto) 7 de 13 malhas com sombra / 13 de 13 com LOD; `Skeleton_Warrior.glb` 1 / 9 de 10; `skull.gltf` 1 / 1 de 1; `wall.glb` 1 / 1 de 1. Superficies sem LOD sao as pequenas demais para simplificar.
- A ferramenta foi testada com um fixture temporario (chave `false`, chave ausente, `.gltf`, alias, referencia em `data/`): detecta, `--fix` corrige so as chaves de malha e a re-auditoria passa.

## 3. Spike Jolt (medido; NAO ativado)
- **A flag `--physics-engine "Jolt Physics"` nao existe no Godot 4.7.2** (ausente em `--help`; e ignorada, sem erro). Medido: com a flag a fisica e identica ao padrao (mesma posicao, mesmo repouso da caixa 0.4900, `ClassDB.class_exists("JoltPhysicsServer3D") == false`).
- O que ativa de verdade: a configuracao `physics/3d/physics_engine = "Jolt Physics"`. Sem editar `project.godot`, um `override.cfg` na **raiz do projeto** funciona (um `override.cfg` ao lado do executavel NAO foi lido). Prova: `get_setting` devolve `Jolt Physics`, `JoltPhysicsServer3D` passa a existir no ClassDB e os numeros mudam (caixa em repouso y=0.4864 contra 0.4900). Como alternar: `docs/BUILD.md` (secao "Experimento: Jolt Physics").
- Testes com Jolt (override.cfg na raiz, DEFAULT = sem): e1 34/34 (21.7 s vs 22.1 s), e2 357/357 (29.6 vs 29.7), e3 334/334 (23.2 vs 24.3), e4 258/258 (21.4 vs 22.1), e5_world 210/210 (24.2 vs 24.9), e5 317/317 (47.6 vs 48.8-49.3), happy OK (48.9 s vs 48.8 s), adventure OK na rodada aquecida (79.5 s vs 83.0 s). **Nenhuma falha nova**; os tempos de parede sao dominados pelo carregamento/relogio de 60 Hz, nao pela fisica.
- Aviso de flaky (independe do motor): a **primeira** rodada de `adventure` falhou nas duas configuracoes (DEFAULT e Jolt) com os mesmos 3 checks (`farm:scrap` estourou o tempo e 2 quests nao entregues), e a segunda passou nas duas. Na rodada final do DEFAULT (apos todas as mudancas) passou (81 s).
- Microbench (`--fixed-fps 60`, 150 corpos rigidos + 40 `CharacterBody3D`, 400 frames): **GodotPhysics 2.97 ms/frame; Jolt 1.43 ms/frame** (~2x). Rampas 15/30/44 graus: posicao final identica (9.618/3.492, 7.543/5.318, 5.000/5.886), 50 graus bloqueia igual nos dois (`on_wall`, acima de `floor_max_angle`). Degraus 0.15/0.30/0.50 m: o personagem para no degrau nos dois motores (sem step-up nativo), x difere em <= 2 mm. Diferenca real: pilha de caixas rigidas (Jolt mais estavel: torres ficam em pe, soma de y 858 contra 139 com as caixas desabadas no GodotPhysics) - irrelevante para o jogo atual (movimento dos personagens e cinematico).
- Ressalvas: nao foi possivel provar pelo log que o servidor dos testes de integracao subiu com Jolt (o override.cfg esta na raiz e o servidor roda com cwd no repo; os checks passaram); o `.pck` exportado nao carrega `override.cfg`. Se for adotar, mudar em Project Settings e revalidar `e2` (combate) e os bots de integracao nos dois lados.

## 4. Spike NavMesh (`tools/spikes/navmesh_spike.gd`; so medir)
`godot --headless --path . --script res://tools/spikes/navmesh_spike.gd [-- --cells=0.25,0.5 --queries=1000 --zones=zone_hub,zone_wild --verbose=1]`.
- Geometria: chao = `PlaneMesh` do tamanho da zona em `NavigationMeshSourceGeometryData3D`; obstaculos do `ZoneDef` (4 muralhas, props com colisao, arvores, portao do puzzle) como `add_projected_obstruction(..., carve=false)` (**com `carve=true` o `agent_radius` e ignorado**: o caminho encostava na construcao). Bake: `NavigationServer3D.bake_from_source_geometry_data` (Recast), agente r=0.5 / h=1.8 / climb 0.25. O cenario decorativo nao tem colisao e nao entra.
- Resultados (headless, GodotPhysics, CPU da VM):

| Zona | celula | obstaculos | bake | poligonos | vertices | consultas aleatorias (1000) |
|---|---|---|---|---|---|---|
| Vila 60x60 | 0.25 | 19 | 14-15 ms | 152 | 124 | media 13 us, pior 50 us, 1000/1000 com caminho |
| Vila | 0.50 | 19 | 8-9 ms | 119 | 90 | media 11 us, pior 65 us |
| Selva 100x80 | 0.25 | 24 | 25-26 ms | 196 | 157 | media 16 us, pior 51 us |
| Selva | 0.50 | 24 | 11-12 ms | 153 | 112 | media 14 us, pior 58 us |

- Contorno: Vila, `Prop_HutOrla` (7x6): reta 11.00 m, caminho 15.28 m (9 pontos), 0 amostras dentro da construcao, folga minima 0.40 m para agente r=0.50 -> CONTORNA. Selva, `Prop_Rock1` (2.4x2.0): reta 6.40 m, caminho 7.49 m (8 pontos), folga 0.47 m -> CONTORNA. Com celula 0.50 a folga caiu para 0.25 m (vila) e 0.06 m (selva): a erosao/simplificacao de Recast corta cantos; usar 0.25 ou somar ~0.15 m ao raio do agente.
- Variante B (parse dos colisores reais via `parse_source_geometry_data` + `WorldBuilder.build_zone` sem visuais): parse 0.4-0.5 ms, bake 16 ms (vila, 172 poligonos) e 31 ms (selva, 210); inclui topos de construcoes como ilhas inalcancaveis, entao a variante A (obstrucoes) e a indicada.
- Avisos do Godot: `agent_height` e arredondado para cima e `agent_max_climb` para baixo na unidade `cell_height`; a malha baixa em y ~ 0.5 acima do chao (usar so XZ); o mapa leva ~5-13 frames de fisica para sincronizar (`map_get_iteration_id >= 2`) antes de aceitar consultas.
- Viabilidade para um E9 (pathing de inimigos): **viavel**. Bake de zona = dezenas de ms (pode ser feito uma vez ao carregar a zona, ate assando no start do servidor), consulta ~15 us (milhares por segundo no orcamento de um tick). Pendencias antes de integrar: o servidor autoritativo precisa criar o mapa no seu processo (`NavigationServer3D` funciona headless), cuidar do portao do puzzle (obstrucao dinamica: re-assar ou `NavigationObstacle3D`), definir raio/altura por tipo de inimigo (uma malha por perfil de agente) e que mundos futuros mais densos custem mais no bake.
- A zona de ruinas nao faz parte do spike pedido; o teste automatico de contorno nao serve nela (a maior caixa e uma parede divisoria de 27 m).
