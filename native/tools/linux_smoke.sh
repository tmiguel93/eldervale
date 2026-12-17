#!/usr/bin/env bash
# Smoke visual headless (Xvfb + Mesa swrast). Uso: native/tools/linux_smoke.sh <build_dir> <saida.png> [args extras do eldervale_native]
# Se a maquina nao tiver libEGL (bgfx/Linux usa EGL), compile native/tools/test_env/egl_glx_shim.c (ver README) e
# aponte EGL_SHIM_DIR para a pasta com libEGL.so.1.
# Com o shim + Xvfb, uma fracao das execucoes (de ~1 em 8 a ~metade, variavel) morre com "X connection broken" (erro de IO do Xlib, origem nao investigada);
# por isso o script tenta ate 8 vezes e so considera sucesso se o PNG foi gerado.
set -uo pipefail
BUILD="${1:?build dir}"; OUT="${2:?png de saida}"; shift 2
rm -f "$OUT" 2>/dev/null || true
for attempt in 1 2 3 4 5 6 7 8; do
  xvfb-run -a -s "-screen 0 1280x720x24" env ${EGL_SHIM_DIR:+LD_LIBRARY_PATH="$EGL_SHIM_DIR"} LIBGL_ALWAYS_SOFTWARE=1 \
    "$BUILD/src/eldervale_native" --demo --frames 150 --shot-frame 110 --fixed-dt 0.0333 --no-audio --shot "$OUT" "$@"
  rc=$?
  if [ $rc -eq 0 ] && [ -s "$OUT" ]; then echo "smoke ok (tentativa $attempt)"; exit 0; fi
  echo "smoke: tentativa $attempt falhou (rc=$rc)" >&2
done
exit 1
