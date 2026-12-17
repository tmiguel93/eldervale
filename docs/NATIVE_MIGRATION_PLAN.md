# Plano de migração para motor nativo C++ (DEC-0042)

Data: 2026-12-17. Estado: DEC-0042 **APPROVED** (aprovada pelo proprietário em 2026-12-17). Fatia vertical 0, Fase 1 (parcial) e Fase 2 (rede ENet + pipeline offline de personagens, parcial) entregues em `native/`; o resto é plano, sem promessa de prazo curto.
O Godot 4.7.2 continua sendo o jogo jogável e a referência de comportamento até a paridade ser provada.

## 1. O que a fatia 0 provou (executado nesta VM Linux, sem GPU)
| Item | Resultado medido |
|---|---|
| Build | Jolt 5.7, bgfx (bx/bimg/bgfx), Recast/Detour 1.6, ozz 0.17, meshoptimizer 1.3, FastNoiseLite, cgltf, nlohmann/json compilam com GCC 11 / C++20 em Release |
| `ctest` (6 testes) | 6/6 passam, 0,39 s no total |
| Ruído | mesma seed ⇒ mesmo checksum (`85bf4fd49751cb32`, seed 1337); seed 4242 difere; alturas em [0; 11,85] m; spawn plano |
| meshoptimizer | chunk rugoso: 6144 → 486 índices (7,9 %), erro relativo 0,0134 (< 0,05); bordas travadas (65 = 65 vértices de borda); vértices do LOD1 são subconjunto exato do original |
| Jolt | esfera no spawn plano repousa (y = chão+raio−0,02; \|v\| = 0); em declive rola (esperado: sem atrito rotacional modelado); personagem sobe rampa de 15° (pés até y = 2,1 m) e para na parede (x = 39,08 para parede em 39,5 e raio 0,4; parado depois); acompanha o terreno com erro máx. 0,17 m |
| Recast/Detour | navmesh de 16 polígonos (plano + parede); caminho de 30,76 m contornando a parede (reta = 16 m); nenhum segmento atravessa a parede; destino fora do mapa ⇒ sem caminho |
| ozz | Barbarian: 41 juntas, 76 clipes lidos do `.glb`; malha skinada de 3342 vértices / 4045 triângulos, altura 2,17 m; idle×run diferem 0,22 m na mão; one-shot de ataque dispara, termina e rejeita clipe inexistente; Knight/Mage/Rogue carregam |
| Dados | 3 classes, 10 inimigos (`.tres`), 2 áreas, 12+12 ícones lidos de `data/` (ex.: `warrior.max_health = 100`, `melee_grunt.max_health = 60`) — **nada duplicado** |
| Render (software, llvmpipe) | OpenGL 4.3 via bgfx; 150 frames em 1,47 s (≈ 9,8 ms/frame de CPU de submissão a 1280×720 *em rasterizador por software*); 25 draw calls; 14 816 triângulos; screenshot em `.tools/scratch/shots/native_slice0_demo.png` |
| Cena de demo | 156 árvores como obstáculos de navmesh (542 polígonos, 36 ms de bake), jogador segue caminho Detour e ataca |

Números de CPU de simulação por frame (demo): física 0,02 ms, animação 0,04 ms (3 personagens, 76 clipes carregados).
**Não** são benchmarks de GPU: não há GPU real nesta VM.

## 2. O que se reaproveita do Godot / o que se reescreve
**Reaproveitar (sem reescrever):** `data/` (classes, inimigos, itens, loot, quests, talentos, diálogos, vfx, ui) — o loader
nativo já lê JSON e `.tres` simples; `shared/contracts/network_protocol.md` (protocolo v2); `backend/` (PostgreSQL/serviços);
`assets/third_party` glTF/OGG/PNG/SVG; `tools/validate_content.mjs` e os testes de conteúdo (neutros de engine); docs/GDD.

**Reescrever:** laço de jogo e cena; câmera (já portada); movimento/colisão (Jolt, protótipo ok); combate, skills, status,
IA de inimigos, loot/XP/quests/inventário/crafting (hoje GDScript: `scripts/combat`, `scripts/ai`, …); servidor autoritativo
headless e cliente de rede (ENet + protocolo v2); UI inteira (HUD, inventário, menus, login, diálogos — hoje `Control`/`NorseTheme`);
VFX (catálogo `data/vfx` precisa de sistema de partículas próprio ou Effekseer runtime); áudio (OGG); cenário/cenas; testes
(os asserts GDScript viram C++/ctest ou testes de protocolo); empacotamento/instalador; ferramentas de edição de mundo.

## 3. Fases (estimativa honesta, em semanas-pessoa; 1 dev experiente em C++/engine)
| Fase | Entrega | sem-pessoa |
|---|---|---|
| 0 | Fatia vertical (feita): terreno, física, nav, anim, render, dados, testes | 0 (concluída) |
| 1 | Núcleo de engine: gerenciador de assets (glTF/PNG/OGG), cena/ECS simples, input remapeável, áudio (miniaudio), render PBR-lite + sombras (CSM) + pós, D3D11/Vulkan (shaderc), profiling | 8–12 (**parcial: ver §3.1**) |
| 2 | Rede: ENet, serialização do protocolo v2, predição/reconciliação do cliente, testes de rede | 4–6 (**parcial: ver §3.2**; falta predição/reconciliação, NetSim, teste em rede real) |
| 3 | Servidor autoritativo headless C++ (20 Hz, Jolt, Detour), integração com `backend/`/PostgreSQL, sessões/auth | 6–10 |
| 4 | Gameplay: combate, 12 skills, status, 10 inimigos + IA, loot, quests, inventário/crafting, talentos, 3 classes (paridade com E2–E6) | 14–22 |
| 5 | UI: framework (RmlUi/Dear ImGui ou próprio), HUD, inventário, menus, diálogos, localização, acessibilidade | 8–12 |
| 6 | VFX: sistema de partículas/trails/decals/screenshake equivalente ao catálogo E8.3; avaliar Effekseer runtime | 6–10 |
| 7 | Conteúdo: mundo Greenwood, cenários, personagens/animações (ver §5), áudio, polimento | 10–20 |
| 8 | QA, performance, segurança/anti-cheat básico, empacotamento Windows, CI, operação | 6–10 |
| **Total** | paridade funcional com o Godot atual | **62–102 sem-pessoa** (≈ 1,5 a 2 anos para 1 dev; ≈ 6–9 meses para 3 devs, com custo de coordenação) |

### 3.1 Fase 1 — o que foi feito (2026-12-17, só o que fecha de verdade na VM Linux sem GPU)
Feito **e executado** (12/12 `ctest`; detalhes de números em `native/README.md`):
- [x] **Assets** (`core/assets`): lê `ASSET_MANIFEST.json` (1 597 ids, 44 aliases), carrega glTF/GLB (cgltf, transformações de nó,
  textura embutida), PNG/JPG (stb_image) e OGG (stb_vorbis → PCM float 48 kHz); cache por id (medido: 2 acertos em 5,4 µs no total);
  mipmaps CPU. SVG (ícones) **não** é decodificado (falha limpa).
- [x] **Cena/ECS** (`core/ecs.h`): sparse-set por componente, handles com geração, `each<A,B,...>`; usado na demo (jogador + inimigos).
  É mínimo: sem hierarquia, sem serialização, sem sistemas agendados.
- [x] **Input remapeável** (`core/input`): ações importadas do `[input]` do `project.godot` (28 ações), bindings teclado/mouse,
  `rebind`/`conflicts`, config JSON (ida e volta). **Não** liga mouse/gamepad/foco de UI na janela (a janela só entrega 7 teclas).
- [x] **Áudio** (`core/audio`): mixer próprio (buses master/music/sfx/ambience/ui, volume, pan, pitch, loop) + `AudioDevice` sobre
  miniaudio. Testado com 12 OGG reais do `oculus_audio_pack` e com o backend `null` do miniaudio (callback em thread real).
  **Não** foi ouvido em hardware real (VM sem placa de som): o backend automático falha aqui, como esperado.
- [x] **Render** (`render/`): PBR-lite (albedo/normal por derivadas/metal-rugosidade), sol direcional com **CSM de 1–3 cascatas**
  (esfera envolvente + snap em texels + PCF 3×3, matemática testada em `core/csm`), HDR RGBA16F, bloom leve, tonemap ACES,
  gradação e vinheta, neblina. Um caminho: OpenGL 4.3.
- [x] **Perfilador** (`core/profiler`): tempo por sistema (aninhado), contadores (draw calls, triângulos), p50/p95/máx, JSON.
- [x] **Shaders offline (preparação)**: opção `-DEV_BUILD_SHADERC=OFF` (padrão), portes `.sc` em `native/shaders/`,
  `cmake/Shaderc.cmake`, e o renderer carrega `.bin` de `EN_SHADER_DIR` se existirem. **Nada disso foi compilado nem testado.**

**Não feito / limites honestos da Fase 1:**
- D3D11/Vulkan/Metal: **não existem de fato** (só preparados no CMake); sem Windows/MSVC e sem GPU real nada foi verificado.
- Desempenho real desconhecido: os tempos medidos são de **Mesa llvmpipe (CPU)**; não servem como orçamento de GPU.
- Câmera isométrica ortográfica: as 3 cascatas saem **com o mesmo raio** (15,6 m) — a vantagem do CSM é pequena nesta câmera; ele
  vale para câmeras em perspectiva/zoom.
- Sem sombra em cascata suave entre cascatas (sem blend), sem AO, sem IBL real (ambiente = hemisférico), sem alpha-test nas sombras.
- Texturas de normal/metal-rugosidade **não existem** nos assets KayKit; o caminho PBR completo só foi exercitado no terreno
  (normal procedural). Personagens continuam "chibi" KayKit (não é o estilo realista pedido).
- Entrada de mouse, UI, rede, combate/IA: fora desta fase (Fases 2–5).
- Smoke visual com xvfb + shim EGL→GLX é instável nesta VM (processo morre com "X connection broken" em parte das execuções;
  `linux_smoke.sh` repete até 8 vezes; causa não investigada).

### 3.2 Fase 2 — o que foi feito (2026-12-17, Linux/GCC 11, sem GPU; 15/15 `ctest`)
**Rede (`native/src/net`, ENet v1.3.18 via FetchContent pinado, em `THIRD_PARTY.md`):**
- [x] **Protocolo v2** em ENet cru (`protocol.*`): `c_hello`/`s_welcome`/`s_reject`/`c_input`/`s_snapshot_c`/`c_caps`/`s_event`/`c_ping`/`s_pong`, validações espelhando `Protocol.validate_*` do GDScript, códigos 1..5. Enquadramento binário próprio (o fio do Godot é Variant): **semântica** igual, **não** interoperável no fio com peer Godot (documentado em `shared/contracts/network_protocol.md`, seção aditiva; `VERSION` continua 2).
- [x] **Snapshot compacto E5.7** (`encodeSnapshot`/`decodeSnapshotPart`/`SnapshotAssembler`): layout idêntico ao `snapshot_codec.gd` (tabela de strings, base em cm, s16/u16, varint, flags). Medido: 200 entidades → 3 partes, maior blob 1196 B (limite 1200), **17,6 B/entidade**; maior pacote 1209 B < MTU de payload 1392 B. Decodificação estrita: todos os truncamentos de um blob de ~1,2 kB, byte sobrando, flags reservadas, kind inválido e id repetido recusados; fuzz de 2 000 blobs aleatórios: 0 aceitos. Erro de quantização dentro do documentado (<= 0,87 cm; yaw <= 5e-5 rad).
- [x] **Servidor e cliente mínimos** (`session.*`): servidor valida hello (versão, build, nome, ticket), `reject(1/2/3/4/5)` + desconexão, token bucket por tipo, timeout de hello (medido ~304 ms para 300 ms), `abuse_limit`, input stale descartado sem contar abuso, clamp de `move`, yaw normalizado, `c_caps` por peer; cliente remonta partes em ordem livre e só entrega snapshot completo.
- [x] **Testes**: `test_net_codec` (74 checagens) e `test_net_loopback` (287 checagens; UDP real em 127.0.0.1, mesmo processo): welcome (id, tick 30, seed), versão errada → `reject(1)`, nome inválido → 2, servidor cheio → 3, ticket ausente/errado → 5 (sem ecoar o ticket), 220 entidades em 3 partes (maior pacote 1201 B), eco de `last_input_seq`, ping/pong, eventos com id repetido ignorado, 6 inputs com NaN → `reject(4)` e `on_left`.
- Não está em `native/`: servidor realtime **não** vai para a Vercel (regra mantida); sem resgate de ticket no backend (só o hook `ticketValidator`); sem predição/reconciliação nem interpolação no cliente; sem simulação de latência/perda (`NetSim`); sem teste entre duas máquinas/NAT; formato legado `s_snapshot` não existe no nativo.

**Pipeline offline de personagens (`native/src/charpipe`, ferramenta `eldervale_char_bake` em `native/tools/char_bake.cpp`):**
- [x] `.glb` (cgltf) → esqueleto + 1 `.ozz` por clipe via API **offline do ozz** (`RawSkeleton`/`RawAnimation`; sem `gltf2ozz`, que não está no build) → `skeleton.ozz`, `anim_<clipe>.ozz`, `manifest.json`.
- [x] Malhas skinadas `.evmesh` (formato próprio `EVM2`): LOD0 e LOD1 dos `.glb` (otimizados com `meshopt_optimizeVertexCache/Fetch`) + **LOD2 gerado** por `meshopt_simplifyWithAttributes` (normal+UV, bordas travadas, erro relativo <= 0,05, vértices = subconjunto exato do LOD0). Texturas base/normal/ORM extraídas dos `.glb`.
- [x] `test_charpipe` (243 checagens, 3 personagens): faz o bake, **recarrega do disco** com o runtime ozz e confere **53 juntas**, 22 clipes, idle 1,042 s e walk 1,042 s (= 25/24 s), 53 trilhas por clipe; amostra idle e walk em 8 instantes (tudo finito; pé esquerdo desloca 0,82 m no walk contra 0,03 m no idle; mão direita idle×walk difere 0,28 m); skinning CPU (LBS) na pose idle e walk: altura 1,79–1,83 m, pés em y ≈ −0,04; pesos somam 1; contagens batem com `docs/ART_PIPELINE.md` (warrior 12 733 v / 18 790 tris LOD0, 6 411 v / 8 502 tris LOD1; LOD2 gerado 5 174 / 5 132 / 7 542 tris para warrior/mage/ranger).
- [x] Runtime `BakedCharacter` (`charpipe/baked_character.*`): lê a pasta do bake, mistura idle→walk→run, one-shot, skinning CPU por submalha.
- Limite: LOD2 do ranger fica em 34 % dos triângulos (malha com camadas coincidentes; já documentado no ART_PIPELINE); sem LOD runtime automático por distância; sem compressão de vértices (`meshopt_encode*` não usado) nem skinning na GPU; um `.ozz` por clipe (sem catálogo/streaming); sem root motion; sem máscaras/camadas parciais de animação.

**Render do personagem skinado (item 3, feito):** `eldervale_native --demo --char warrior|mage|ranger [--zoom Z]` faz o bake sob demanda em `./char_cache/<nome>`, carrega `BakedCharacter` e desenha as 12 submalhas texturizadas (albedo JPEG + normal + ORM) com o renderer bgfx; o jogador anima idle/run/ataque. Screenshot (Xvfb + shim EGL + llvmpipe): `.tools/scratch/shots/native_phase2_warrior.png` e `..._close.png` — o guerreiro realista aparece skinado, texturizado e em pose de corrida (visto por inspeção humana/IA da imagem; não há comparação automática). **Não** foi medido desempenho (CPU skinning de 12,7 mil vértices/quadro em llvmpipe), e o smoke continua instável (`X connection broken`).

**Não verificado na Fase 2:** Windows/MSVC (ENet usa `ws2_32`/`winmm` no CMake, **nunca compilado**), GLFW, GPU real, D3D11/Vulkan, rede fora de loopback (latência/perda/NAT), RAM/CPU do servidor sob 4 clientes reais.

A faixa é ampla de propósito: a maior incerteza é a Fase 4 (comportamento já validado no Godot precisa ser reproduzido
bit a bit onde o servidor é autoritativo) e a Fase 7 (arte).

## 4. Riscos
1. **Paridade e regressão**: o Godot tem centenas de asserts (só e1–e4 e e8_scenery somam 1 235); sem eles a migração perde a rede de segurança. Mitigação: manter o
   servidor Godot como oráculo (testes de conformidade de protocolo/estado) até a Fase 8.
2. **Ferramental**: Godot dá editor, importador, UI, áudio, partículas, shaders e export de graça; tudo isso vira custo próprio.
3. **Render multi-API**: shaders hoje só GLSL/OpenGL; D3D11/Vulkan exigem `shaderc` (compilação pesada: dawn/tint) e CI.
4. **Dois jogos em paralelo**: ao manter Godot jogável e portar, o conteúdo diverge. Mitigação: dados únicos em `data/`.
5. **Arte**: ver §5; sem arte realista licenciável, a migração não muda o visual.
6. **Plataforma**: só Linux/VM verificado; Windows/MSVC/GLFW/WGL não testados (o jogo alvo é Windows).
7. **Determinismo**: Jolt nativo vs. Jolt do Godot 4.7.2 (já ativo, DEC-0041) podem divergir em versão/parâmetros.

## 5. Personagens realistas (ARPG sombrio): o que existe de verdade
Verificado nesta entrega (licenças lidas nas fontes; não inventei asset):
- **KayKit Adventurers/Skeletons** e **Quaternius** (já no repo): CC0-1.0 conforme `docs/ASSET_CREDITS.md`. Estilo *low-poly
  estilizado/"chibi"* — **não** é realista. Servem de placeholder funcional (rig + 76 clipes, o que a fatia 0 usa).
- **MakeHuman** (https://static.makehumancommunity.org/about/license.html): código AGPL (MPFB: GPL); "todos os *core assets*
  são CC0" e derivados dispensam atribuição. A página **não** declara licença dos *system/community assets* — checar cada um.
  Dá humanoides realistas com esqueleto, mas sem roupa/armadura sombria pronta, sem animações de combate: exige Blender
  (retopologia, armadura, retarget) = trabalho de arte significativo.
- **Mixamo** (https://helpx.adobe.com/en/creative-cloud/faq/mixamo-faq.html): personagens e animações "royalty free" para
  projetos pessoais/comerciais, inclusive jogos; **não é CC0** e o FAQ não trata de redistribuir os arquivos brutos
  (não comitar no repositório público sem ler o EULA). Fantasia sombria realista é limitada (poucos modelos).
- **Sketchfab / OpenGameArt / itch.io**: licença **por asset** (CC0, CC-BY, CC-BY-NC…). Não avaliei modelos específicos;
  qualquer item precisa de verificação individual e crédito quando CC-BY.
- Pago (Synty, Unreal Marketplace, Unity Asset Store): fora do escopo pela regra "sem dependências pagas sem autorização";
  a licença da Unreal Marketplace costuma restringir uso a UE.

**Lacunas:** não encontrei (nem verifiquei) um kit CC0 completo de personagens *realistas, sombrios, riggados e animados
para combate* com armaduras/variações. Caminhos honestos: (a) comissionar/contratar arte; (b) MakeHuman + Blender +
retarget Mixamo/KayKit para o esqueleto padrão (semanas de arte por personagem); (c) autorizar compra de pacote pago e
conferir a licença de redistribuição; (d) manter o estilo atual e investir em iluminação/materiais/VFX (Material Maker para
texturas próprias). **Decisão pendente do proprietário.**

## 6. Próximo passo recomendado
A Fase 1 está parcialmente feita (§3.1). Próximo: ligar o `shaderc`/D3D11 no Windows (onde há RAM), depois a Fase 2 (rede/ENet) **e** definir
a fonte de arte (§5) antes de gastar semanas em gameplay. Alternativa de menor risco: manter Godot como produto e usar `native/` só como
laboratório (servidor autoritativo headless C++ costuma ser o ganho mais claro).
