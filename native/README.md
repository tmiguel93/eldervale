# Eldervale Native — fatia vertical 0 + Fase 1 parcial + Fase 2 parcial (motor C++)

Prova de conceito da migração para motor nativo (DEC-0042). **O jogo jogável continua sendo o Godot** (`project.godot`,
`scripts/`, `scenes/`): nada do Godot foi alterado ou removido. Aqui há só a base técnica e uma cena de demonstração.

## O que existe (e foi executado)
| Módulo (`src/`) | Biblioteca | O que faz |
|---|---|---|
| `terrain/` | FastNoiseLite + meshoptimizer | heightmap determinístico por seed, 128×128 células em chunks de 32, LOD1 simplificado com bordas travadas |
| `physics/` | Jolt 5.7 | malha estática do terreno, caixas, esfera dinâmica, `CharacterVirtual` (rampa, parede, degraus), passo fixo **20 Hz** |
| `nav/` | Recast + Detour 1.6 | bake sobre terreno+obstáculos, `findPath` (caminho reto suavizado) |
| `anim/` | ozz-animation 0.17 + cgltf | esqueleto e 76 clipes lidos direto do `.glb` KayKit, mistura idle/run, one-shot de ataque, skinning CPU |
| `data/` | nlohmann/json | lê `data/classes/*.json`, `data/areas/greenwood.json`, `data/ui/icons.json` e os inimigos `.tres` **sem copiar nada** |
| `render/` | bgfx (OpenGL 4.3) | terreno em chunks com LOD, personagens, luz direcional + hemisférica + neblina, sombra "blob", screenshot |
| `platform/` | GLFW (Win/Linux completo) ou Xlib | janela e teclado |
| `core/assets` | cgltf + stb_image + stb_vorbis | lê `assets/ASSET_MANIFEST.json` (ids + aliases), carrega GLB/glTF (estático, nós aplicados), PNG/JPG, OGG→PCM float 48 kHz; **cache por id**; mipmaps CPU |
| `core/ecs.h` | — | ECS mínimo (sparse-set, handles com geração, `each<A,B>`); componentes `Transform`, `Name`, `Renderable` |
| `core/input` | nlohmann/json | ações remapeáveis (importa o `[input]` do `project.godot`: 28 ações), bindings teclado/mouse, `rebind`/`conflicts`, config JSON, `InputState` (down/pressed/released/axis/vector) |
| `core/audio` | miniaudio (só `ma_device`) | mixer próprio com buses (master/music/sfx/ambience/ui), volume, pan, pitch, loop; `AudioDevice` (backend real ou `null`) |
| `core/csm` | — | matemática de sombras em cascata (esfera envolvente, snap em texels, ortográfica GL ou D3D), testável sem GPU |
| `core/profiler` | nlohmann/json | tempo por sistema (aninhado), contadores, p50/p95/máx, JSON (`--profile arq.json`) |
| `core/proc_tex` | — | texturas procedurais ladrilháveis (normal map e variação de albedo do terreno) |
| `render/` (Fase 1) | bgfx | PBR-lite + CSM (1–3 cascatas, PCF 3×3) + alvo HDR RGBA16F + bloom + tonemap ACES + gradação/vinheta + neblina |
| `net/` | ENet v1.3.18 | protocolo v2 (hello/welcome/reject/input/snapshot compacto E5.7/caps/eventos/ping), `Server` e `Client` mínimos, validação e rate limit; ver `shared/contracts/network_protocol.md` ("Transporte nativo C++") |
| `charpipe/` | ozz offline + cgltf + meshoptimizer | pipeline offline `.glb` → `.ozz` + malhas `.evmesh` (LOD0/1/2) e runtime `BakedCharacter` (idle/walk/run/one-shot + skinning CPU) |
| `game/` | — | câmera isométrica idêntica à do Godot (`iso_camera.gd`: yaw 45°, pitch 50°, ortográfica 14 m, distância 30), laço a 20 Hz |

## Compilar — Windows (MSVC)
Pré-requisitos: Visual Studio 2022 (workload C++), CMake ≥ 3.25, Git.
```
cd native
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
.tools\native-build\windows-msvc-release\src\Release\eldervale_native.exe --demo
```
O binário fica em `.tools/native-build/windows-msvc-release/` (já ignorado pelo git). No Windows o renderer usa OpenGL
(WGL) com os shaders GLSL embutidos; D3D11 exige portar os shaders com `shaderc` (ver "Limitações").
**Não foi compilado no Windows** nesta entrega (a VM é Linux): o preset e o caminho GLFW são não verificados.

## Compilar — Linux
```
cd native
cmake --preset linux-release
cmake --build --preset linux-release          # -j2: a VM de 3 GB estoura com -j4
ctest --preset linux-release
```
Sem GLFW completo (faltam headers `Xrandr/Xinerama/Xcursor/XInput2`) o CMake escolhe sozinho `NATIVE_WINDOW_BACKEND=X11`
(Xlib puro). Para forçar: `-DNATIVE_WINDOW_BACKEND=GLFW|X11|NONE` (`NONE` = só núcleo e testes, sem janela).

### Build offline / espelhado
`FetchContent` clona do GitHub. Para ambiente sem acesso ao GitHub durante o configure, clone as dependências nas tags de
`THIRD_PARTY.md` e use `native/tools/offline_configure.sh` (variáveis `DEPS` e `BUILD`).
No sandbox usado aqui o build foi feito em disco local da VM (`~/nw/build`), **não** em `.tools/native-build`, porque o
mount do repositório não permite apagar arquivos e o `git`/`make` precisam deletar locks/temporários.

## Testes (headless, ctest)
`test_terrain`, `test_meshopt`, `test_physics`, `test_nav`, `test_data`, `test_anim` (fatia 0), da Fase 2 `test_net_codec`, `test_net_loopback`, `test_charpipe` (ver abaixo) e, da Fase 1, `test_profiler`,
`test_ecs`, `test_input`, `test_assets`, `test_audio`, `test_csm`: **15 de 15 passam** (Linux/GCC, 2026-12-17; eram 12 de 12 antes da Fase 2). Checagens da Fase 1:
profiler 21, ecs 18, input 39, assets 35, audio 29, csm 62. Exigem a raiz do repo (`NATIVE_GAME_ROOT`, padrão `native/..`).
- `test_audio` decodifica 12 OGG reais (142 s de áudio), confere volume por bus (razão 0,50), pan, loop, fim de voz e roda o
  callback do miniaudio em thread real com o backend `null` (sem placa de som). O backend automático falha na VM (esperado).
- `test_csm` varre 1 215 pontos das fatias e confere que todos caem dentro do volume de cada cascata; 20 passos de 0,1 texel da
  câmera geram só 4 matrizes distintas (snap funciona).
- Os testes **não** cobrem o renderer (precisa de contexto GL): ver "Smoke visual".

## Smoke visual
```
native/tools/linux_smoke.sh <build_dir> .tools/scratch/shots/native_phase1_a.png [--no-shadows] [--no-post] [--profile perfil.json]
```
O script repete até 8 vezes: com o shim EGL→GLX o processo morre com "X connection broken" em parte das execuções (causa não
investigada; a imagem é idêntica byte a byte entre execuções com `--fixed-dt`).
Usa `xvfb-run` + Mesa llvmpipe (`LIBGL_ALWAYS_SOFTWARE=1`). O bgfx no Linux cria o contexto GL **via EGL** e esta VM não
tem `libEGL.so.1`; por isso `native/tools/test_env/egl_glx_shim.c` (só para teste; não vai no jogo) traduz as ~25 chamadas
EGL para GLX:
```
gcc -shared -fPIC -O1 -o $HOME/shim/libEGL.so.1 native/tools/test_env/egl_glx_shim.c -lX11 -lGL
EGL_SHIM_DIR=$HOME/shim native/tools/linux_smoke.sh build shot.png
```
Em máquina com GPU/driver normal (libEGL do driver) o shim não é necessário.

## Rede e personagens (Fase 2)
- Testes: `test_net_codec` (protocolo/snapshot, sem rede), `test_net_loopback` (UDP real em 127.0.0.1; porta derivada do PID), `test_charpipe`
  (bake de warrior/mage/ranger em `<build>/tests/charpipe_out`, recarrega e amostra idle/walk, 53 juntas). Total: **15 de 15** ctest passam (Linux/GCC).
- Ferramenta: `eldervale_char_bake <lod0.glb> <lod1.glb|-> <saida> [--lod2-ratio R] [--lod2-error E]`, ex.:
  `eldervale_char_bake assets/characters_realistic/warrior.glb assets/characters_realistic/warrior_lod1.glb /tmp/warrior`.
- Demo com o personagem realista: `eldervale_native --demo --char warrior --zoom 0.5` (bake automático em `./char_cache/<nome>`).
- O servidor realtime ENet **não** vai para a Vercel. Windows/MSVC não verificado.

## Executável
`eldervale_native [--demo] [--frames N] [--shot arq.png] [--shot-frame K] [--noop] [--w W --h H] [--seed N] [--fixed-dt S]`
- sem `--demo`: WASD move (relativo à câmera), Espaço ataca, Esc sai.
- `--demo`: o guerreiro segue o caminho Detour até o primeiro inimigo (por entre as árvores) e ataca.
- Fase 1: `--no-shadows`, `--no-post`, `--cascades N`, `--shadow-size N`, `--no-audio`, `--profile perfil.json`.
  Na demo o áudio toca `ambforst_forest_loop_01` e whoosh/espada no ataque (backend `null` se não houver placa de som).
- `--noop`: backend Noop do bgfx (sem GPU); `EN_SKIP_DRAW=1` pula terreno/cenário (depuração); `EN_BGFX_TRACE=1` liga o trace.

## Shaders offline (D3D11/Vulkan) — preparado, NÃO testado
Por padrão os shaders são GLSL 4.3 embutidos (`render/shaders_glsl.cpp`, só OpenGL). Para compilar offline com o `shaderc` do bgfx
(num Windows com MSVC e RAM; **não** compilado aqui):
```
cmake --preset windows-msvc-release -DEV_BUILD_SHADERC=ON
cmake --build --preset windows-msvc-release        # gera <build>/shaders/{dx11,glsl,spirv}/*.bin
set EN_SHADER_DIR=<build>\shaders                   # o renderer prefere os .bin ao GLSL embutido
```
Os portes `.sc` estão em `native/shaders/` (`vs_/fs_scene|shadow|fullscreen|bright|blur|composite`, `varying.def.sc`); `fs_scene.sc`
foi escrito à mão a partir do GLSL e provavelmente precisa de ajustes no primeiro build. A criação de contexto D3D11/Vulkan no
renderer (`init` hoje só pede OpenGL ou Noop) **não** está implementada.

## Limitações conhecidas
- Shaders: só GLSL 4.3 (OpenGL) foi executado. D3D11/Vulkan/Metal: ver a seção acima (preparado, não testado).
- Sombras: CSM real (Fase 1), mas sem blend entre cascatas, sem AO, sem IBL; na câmera ortográfica as cascatas têm o mesmo raio.
- Tempos medidos (≈ 60–115 ms/quadro a 1280×720) são de Mesa llvmpipe em CPU, **não** representam GPU.
- Sem UI, sem rede, sem combate/IA: ver o plano. Áudio não foi ouvido em hardware.
- Personagens = KayKit CC0 (estilo "chibi"). **Não** são o "realista sombrio" pedido: ver seção própria em
  `docs/NATIVE_MIGRATION_PLAN.md`.
- GLFW e Windows não verificados aqui.
