#!/usr/bin/env bash
# Configura o build nativo SEM rede para o FetchContent: usa clones locais ja feitos (ver native/README.md, "Build offline").
# Uso: DEPS=/caminho/deps BUILD=/caminho/build native/tools/offline_configure.sh [-D...extra]
# DEPS deve conter: bgfx.cmake bx bimg bgfx JoltPhysics recastnavigation ozz-animation meshoptimizer FastNoiseLite cgltf json glfw miniaudio enet
set -euo pipefail
SRC="$(cd "$(dirname "$0")/.." && pwd)"
DEPS="${DEPS:?defina DEPS}"; BUILD="${BUILD:?defina BUILD}"
exec cmake -S "$SRC" -B "$BUILD" -G "${GENERATOR:-Unix Makefiles}" -DCMAKE_BUILD_TYPE=Release \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
  -DFETCHCONTENT_SOURCE_DIR_BGFX_CMAKE="$DEPS/bgfx.cmake" -DBX_DIR="$DEPS/bx" -DBIMG_DIR="$DEPS/bimg" -DBGFX_DIR="$DEPS/bgfx" \
  -DFETCHCONTENT_SOURCE_DIR_JOLTPHYSICS="$DEPS/JoltPhysics" -DFETCHCONTENT_SOURCE_DIR_RECASTNAVIGATION="$DEPS/recastnavigation" \
  -DFETCHCONTENT_SOURCE_DIR_OZZ_ANIMATION="$DEPS/ozz-animation" -DFETCHCONTENT_SOURCE_DIR_MESHOPTIMIZER="$DEPS/meshoptimizer" \
  -DFETCHCONTENT_SOURCE_DIR_FASTNOISELITE="$DEPS/FastNoiseLite" -DFETCHCONTENT_SOURCE_DIR_CGLTF="$DEPS/cgltf" -DFETCHCONTENT_SOURCE_DIR_MINIAUDIO="$DEPS/miniaudio" \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="$DEPS/json" -DFETCHCONTENT_SOURCE_DIR_GLFW="$DEPS/glfw" -DFETCHCONTENT_SOURCE_DIR_ENET="$DEPS/enet" "$@"
