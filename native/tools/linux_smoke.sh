#!/usr/bin/env bash
# Smoke visual headless (Xvfb + Mesa swrast). Uso: native/tools/linux_smoke.sh <build_dir> <saida.png>
# Se a maquina nao tiver libEGL (bgfx/Linux usa EGL), compile native/tools/test_env/egl_glx_shim.c (ver README) e
# aponte EGL_SHIM_DIR para a pasta com libEGL.so.1.
set -euo pipefail
BUILD="${1:?build dir}"; OUT="${2:?png de saida}"
exec xvfb-run -a -s "-screen 0 1280x720x24" env ${EGL_SHIM_DIR:+LD_LIBRARY_PATH="$EGL_SHIM_DIR"} LIBGL_ALWAYS_SOFTWARE=1 \
  "$BUILD/src/eldervale_native" --demo --frames 150 --fixed-dt 0.0333 --shot "$OUT"
