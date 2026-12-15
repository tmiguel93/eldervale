# E8 — Stack open source avaliada (Jolt, Terrain3D, Effekseer, Recast e outras)

Pedido do usuario (2026-12-15): incorporar 11 repositorios ao Eldervale e a projetos futuros.
Metodo: licenca e README lidos de cada repositorio; o que o Godot 4.7.2 ja embute foi checado no binario
(`ClassDB`: FastNoiseLite e NavigationMesh existem; Jolt so com a setting explicita); testes e spikes rodados no projeto (secao 3).
Binarios de release (Terrain3D, EffekseerForGodot4) dao 403 nesta VM e **nao foram baixados nem testados**.

## 1. Matriz de decisao

| Repositorio | Licenca | O que e | Relacao com o Godot 4.7 | Decisao no Eldervale |
|---|---|---|---|---|
| jrouwe/JoltPhysics | MIT | Motor de fisica 3D | Godot traz Jolt integrado (opcional desde 4.4; padrao em projetos novos desde 4.6, segundo `docs/engine-reference`; neste projeto o `DEFAULT` nao e Jolt) | **Usar o embutido**; nada a vendorar. Spike na secao 3 |
| TokisanGames/Terrain3D | MIT | Terreno editavel (GDExtension C++) | Plugin externo, binario por plataforma | **Adiar** (ver 2) |
| effekseer/Effekseer | MIT | Editor de particulas + runtimes | Godot via plugin separado (GDExtension); autoria exige o editor Windows | **Adiar**; o catalogo de VFX do E8.3 cobre o escopo atual |
| calderpg/voxelized_geometry_tools | BSD-3 | Mapas voxel/SDF, pacote ROS 2 | Sem relacao com Godot | **Rejeitar** (robotica) |
| recastnavigation | zlib | Geracao de navmesh e Detour | E o que o NavigationServer3D do Godot usa para bake | **Usar via Godot**; spike na secao 3; pathing de inimigos fica para E9 |
| RodZill4/material-maker | MIT | Editor procedural de texturas (feito em Godot) | Exporta materiais/shaders para Godot | **Ferramenta de autoria do usuario** (GUI, roda no Windows); saidas sao do usuario |
| guillaumeblanc/ozz-animation | MIT | Runtime/pipeline de animacao C++ | Godot ja tem AnimationPlayer/AnimationTree | **Rejeitar** para Godot (serve a engine propria) |
| zeux/meshoptimizer | MIT | Otimizacao de malhas, LOD | O importador do Godot ja o usa (`meshes/generate_lods`, `create_shadow_meshes`) | **Usar via import**; auditoria em `tools/import_audit.mjs` |
| Auburn/FastNoiseLite | MIT | Ruido procedural | Classe `FastNoiseLite` nativa | **Adotar** no cenario (agrupamentos/clareiras), so cliente |
| bkaradzic/bgfx | BSD-2 | Camada de render multi-API | Godot tem renderer proprio | **Rejeitar** para Godot |
| Donchitos/Claude-Code-Game-Studios | MIT | Template de agentes/skills/hooks para jogos | Tem referencias de Godot 4.7 | **Adotar parcialmente** (secao 4) |

## 2. Por que Terrain3D e Effekseer ficaram adiados

- **Terrain3D**: o terreno real exigiria altura no servidor autoritativo (movimento, colisao, spawn) e nos clientes,
  o que muda arquitetura e dados persistentes de zona. AGENTS.md pede parar e consultar nesses casos. Alem disso o binario
  nao foi obtenivel nesta VM. Reavaliar quando o GDD pedir relevo (colinas, desniveis) alem de arenas planas.
  Para projetos Godot futuros com mundo aberto e a primeira opcao a testar.
- **Effekseer**: os 43 efeitos do E8.3 sao dados + `CPUParticles3D`, com pool, limite, quality scaling e `--reduce-motion`.
  Trocar de sistema agora jogaria fora testes (329) sem ganho medido. Reavaliar se o usuario quiser VFX autoral de maior fidelidade
  (exige instalar o editor do Effekseer no Windows e o plugin Godot 4, nao verificado aqui).

## 3. Resultados medidos (Godot 4.7.2 Linux headless, software GL; sem GPU real)

**Ruido (FastNoiseLite) no cenario** — `scripts/scenery/noise_field.gd` (`SceneryNoise`), bloco opcional `noise` por regra de scatter
(freq, threshold, octaves, type, invert, salt), seed FNV-1a por zona e regra. Ativado em 6 regras (flores e floresta da vila; floresta,
arvores mortas, pedras externas e tocos da Mata Selvagem). Regra sem `noise` gera o mesmo plano de antes (digests travados no teste).
O efeito e **sutil** (aglomerados e clareiras leves, sem buracos na borda): ver `docs/img/e8_5_noise_before_after.png`.
Orcamento Medio zoom 1.0: vila 335->334 draws e 70960->70657 prim.; selva 219->223 draws e 55367->57515 prim.; dentro de 500 draws / 100k prim.
Tom do chao por ruido nao foi feito (custaria textura por pixel). `e8_scenery` 209 -> 252, os 209 antigos intactos. Detalhes: `docs/E8_NOISE_LOD.md`.

**Auditoria de LOD/meshoptimizer** — `tools/import_audit.mjs` (chamada por `validate_content`): 128 modelos usados de 612 no manifest,
**128 ja tinham** `generate_lods` e `create_shadow_meshes`; nenhum `.import` precisou mudar. LOD e shadow mesh reais confirmados carregando os `.scn` importados.

**Jolt** — achado importante: o Godot 4.7.2 **nao tem a flag `--physics-engine`** (e ignorada em silencio). Um teste meu anterior com essa flag
nao provava nada e foi descartado. Jolt so ativa com `physics/3d/physics_engine="Jolt Physics"` (ou `override.cfg` na raiz do projeto);
o padrao `DEFAULT` do projeto **nao e Jolt** aqui (`JoltPhysicsServer3D` ausente). Com Jolt de verdade: e1, e2, e3, e4, e5, e5_world, happy e adventure
passam igual ao padrao, sem falhas novas; tempos parecidos. Microbench (150 rigidos + 40 CharacterBody3D, 400 frames): GodotPhysics 2,97 ms/frame vs Jolt 1,43 ms/frame.
Rampas e degraus: mesmo resultado. Limite da prova: nao confirmei pelo log que o servidor dos testes de integracao subiu com Jolt.
**`project.godot` nao foi alterado**: trocar o motor do servidor autoritativo e decisao do proprietario (DEC-0040). Como testar: `docs/BUILD.md`.

**Navmesh (Recast via NavigationServer3D)** — `tools/spikes/navmesh_spike.gd`. Vila (cell 0,25): bake 14-15 ms, 152 poligonos, consulta ~13 us.
Selva: 25-26 ms, 196 poligonos, ~16 us. Caminho contorna construcao e pedra (folga minima 0,40 e 0,47 m para raio 0,5). Usar cell 0,25 (com 0,5 a folga some).
Viavel para pathing de inimigos (E9); pendencias: mapa no processo do servidor, portao do puzzle dinamico, uma malha por perfil de agente.
Nao integrado ao servidor.

**Flaky conhecido:** a 1a rodada fria do `adventure` falhou em 3 checks nas duas configuracoes de fisica e passou na seguinte; nao e ligado a fisica nem ao cenario.

## 4. Claude-Code-Game-Studios: o que entrou e o que nao entrou

Entrou (MIT, com atribuicao):
- `docs/engine-reference/godot/`: mudancas de API 4.4 a 4.7 para agentes nao emitirem API antiga (VERSION.md adaptado ao 4.7.2).
- `docs/agents/`: 4 agentes de revisao (GDScript, VFX/tech art, performance, netcode) **reescritos** para o AGENTS.md do Eldervale.
  Ativacao manual em `.claude/agents/` (o dispositivo remoto nao grava ali).

Nao entrou, de proposito:
- Os 49 agentes e 78 skills completos: o protocolo deles pede aprovacao a cada escrita, o que trava execucao autonoma e
  contradiz a autorizacao ponta a ponta do usuario; varios duplicam AGENTS.md e `tools/validate_content.mjs`.
- Hooks e `project.yaml`: o Eldervale ja tem seu fluxo (AGENTS.md, testes por diretorio, validate_content).
Ideias aproveitaveis depois, se fizer sentido: `gate-check`, `perf-profile`, `asset-audit`, `smoke-check`.

## 5. Para projetos futuros
Ver a skill de stack de jogos proposta ao usuario e `docs/engine-reference/`. Regra pratica: antes de adicionar uma biblioteca,
confirme se a engine ja a embute; so depois avalie binario externo, licenca e custo de arquitetura.
