# Eldervale Native — fatia vertical 0 (motor C++)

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
`test_terrain`, `test_meshopt`, `test_physics`, `test_nav`, `test_data`, `test_anim` (6 de 6 passam; números no relatório da
entrega e em `docs/NATIVE_MIGRATION_PLAN.md`). Exigem a raiz do repo (`NATIVE_GAME_ROOT`, padrão `native/..`).

## Smoke visual
```
native/tools/linux_smoke.sh <build_dir> .tools/scratch/shots/native_demo.png
```
Usa `xvfb-run` + Mesa llvmpipe (`LIBGL_ALWAYS_SOFTWARE=1`). O bgfx no Linux cria o contexto GL **via EGL** e esta VM não
tem `libEGL.so.1`; por isso `native/tools/test_env/egl_glx_shim.c` (só para teste; não vai no jogo) traduz as ~25 chamadas
EGL para GLX:
```
gcc -shared -fPIC -O1 -o $HOME/shim/libEGL.so.1 native/tools/test_env/egl_glx_shim.c -lX11 -lGL
EGL_SHIM_DIR=$HOME/shim native/tools/linux_smoke.sh build shot.png
```
Em máquina com GPU/driver normal (libEGL do driver) o shim não é necessário.

## Executável
`eldervale_native [--demo] [--frames N] [--shot arq.png] [--shot-frame K] [--noop] [--w W --h H] [--seed N] [--fixed-dt S]`
- sem `--demo`: WASD move (relativo à câmera), Espaço ataca, Esc sai.
- `--demo`: o guerreiro segue o caminho Detour até o primeiro inimigo (por entre as árvores) e ataca.
- `--noop`: backend Noop do bgfx (sem GPU); `EN_SKIP_DRAW=1` pula terreno/cenário (depuração); `EN_BGFX_TRACE=1` liga o trace.

## Limitações conhecidas
- Shaders: só GLSL 4.3 (OpenGL). D3D11/Vulkan/Metal: portar com `shaderc` (desligado por custo de build: dawn/tint).
- Sem sombras reais (só blob), sem pós-processamento, sem UI, sem áudio, sem rede, sem combate/IA: ver o plano.
- Personagens = KayKit CC0 (estilo "chibi"). **Não** são o "realista sombrio" pedido: ver seção própria em
  `docs/NATIVE_MIGRATION_PLAN.md`.
- GLFW e Windows não verificados aqui.
