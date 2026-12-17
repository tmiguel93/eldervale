# Terceiros do motor nativo (`native/`)

Todas as dependencias sao **permissivas** e entram por `FetchContent` (`native/cmake/Deps.cmake`) com `GIT_TAG` fixo e
`GIT_SHALLOW`. Os commits abaixo foram resolvidos com `git ls-remote`/clone em 2026-12-17 e conferidos nos builds.
Exceto os dois arquivos `stb` abaixo (vendorizados), nenhum codigo de terceiros e copiado para o repositorio (so referenciado por tag).

| Biblioteca | Uso no motor | Licenca | Tag | Commit |
|---|---|---|---|---|
| [bkaradzic/bgfx.cmake](https://github.com/bkaradzic/bgfx.cmake) | CMake de bx/bimg/bgfx | BSD-2-Clause | `v1.176.9687-626` | `a70ed301fbe8be84e34f9f19b8cc3750ccaf70f6` |
| ↳ [bx](https://github.com/bkaradzic/bx) (fixado por bgfx.cmake) | base/matematica | BSD-2-Clause | — | `e5f362d7b0f3b2290aca95e29b5c2757d143488b` |
| ↳ [bimg](https://github.com/bkaradzic/bimg) (idem) | decodifica PNG, grava screenshot | BSD-2-Clause | — | `8ac8ecf85671fb4923bf8e4ca53c1af38563298a` |
| ↳ [bgfx](https://github.com/bkaradzic/bgfx) (idem) | render multi-API | BSD-2-Clause | — | `d9600d6b14925d99119b20cbdece948405895318` |
| [jrouwe/JoltPhysics](https://github.com/jrouwe/JoltPhysics) | fisica, `CharacterVirtual` | MIT | `v5.7.0` | `cf16769bb0ede9c45d57d06068ff0689e9702f5c` |
| [recastnavigation](https://github.com/recastnavigation/recastnavigation) | bake de navmesh + Detour | zlib | `v1.6.0` | `6dc1667f580357e8a2154c28b7867bea7e8ad3a7` |
| [guillaumeblanc/ozz-animation](https://github.com/guillaumeblanc/ozz-animation) | esqueleto/clipes/mistura | MIT | `0.17.0` | `744eb9d99f606eda849acb0b1204f7a3dc20bca1` |
| [zeux/meshoptimizer](https://github.com/zeux/meshoptimizer) | simplificacao/LOD | MIT | `v1.3` | `9e1f07b159d3cb777f1c67ed31fc11fd117986f4` |
| [Auburn/FastNoiseLite](https://github.com/Auburn/FastNoiseLite) | ruido do terreno (header unico) | MIT | `v1.1.1` | `7ccfbc16eb1c932568f177d63a9ba51d89bbe516` |
| [glfw/glfw](https://github.com/glfw/glfw) | janela/entrada (Windows e Linux completo) | zlib/libpng | `3.4` | `7b6aead9fb88b3623e3b3725ebb42670cbe4c579` |
| [jkuhlmann/cgltf](https://github.com/jkuhlmann/cgltf) | le glTF/GLB (header unico) | MIT | `v1.15` | `360db1a95480fe102ae9c69b27c5d101167ff5ba` |
| [nlohmann/json](https://github.com/nlohmann/json) | le `data/*.json` | MIT | `v3.12.0` | `55f93686c01528224f448c19128836e7df245f72` |
| [mackron/miniaudio](https://github.com/mackron/miniaudio) | dispositivo de audio (header unico; so `ma_device`) | MIT-0 / dominio publico | `0.11.22` | `350784a9467a79d0fa65802132668e5afbcf3777` |
| [lsalzman/enet](https://github.com/lsalzman/enet) | rede UDP (`native/src/net`): handshake, snapshots, inputs (protocolo v2) | MIT | `v1.3.18` | `2662c0de09e36f2a2030ccc2c528a3e4c9e8138a` |
| [nothings/stb](https://github.com/nothings/stb) — `stb_image.h` v2.34, `stb_vorbis.c` v1.25 (**vendorizados** em `native/third_party/stb/`, baixados do branch master em 2026-12-17) | PNG/JPG e OGG | MIT / dominio publico | — | — |

Fora do build (referencias): `calderpg/voxelized_geometry_tools` (BSD-3, ROS 2: rejeitada, ver `docs/E8_OSS_STACK.md`),
`Donchitos/Claude-Code-Game-Studios` (MIT: metodo de trabalho, nao dependencia), Terrain3D/Effekseer/Material Maker
(ver `docs/NATIVE_MIGRATION_PLAN.md`).

Assets usados na demo: KayKit Adventurers (CC0-1.0), ja creditados em `docs/ASSET_CREDITS.md`.

## Observacoes de build (verificadas)
- `bgfx.cmake` busca bx/bimg/bgfx por `FetchContent` (commits acima, fixados por ela); sem submodulos.
- shaderc **desligado** (`BGFX_BUILD_TOOLS=OFF`): puxa dawn/tint (>2000 unidades de compilacao). Os shaders sao GLSL 4.3
  "raw" embutidos (`src/render/shaders_glsl.cpp`); para D3D11/Vulkan e preciso portar com shaderc (Windows).
- Jolt: `ENABLE_ALL_WARNINGS=OFF` porque o GCC 11 dispara `-Werror=uninitialized` falso-positivo em `HashTable.h`.
- Recast 1.6.0 declara `cmake_minimum_required < 3.5`: o CMake >= 4 exige `CMAKE_POLICY_VERSION_MINIMUM=3.5` (ja no `CMakeLists.txt`).
