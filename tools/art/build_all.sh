#!/usr/bin/env bash
# Regenera todos os personagens realistas. Uso: tools/art/build_all.sh [WORKDIR] [PYTHON]
# Requer: python 3.11 com bpy==5.0.1 numpy scipy pillow (ver docs/ART_PIPELINE.md) e clone CC0 de makehumancommunity/mpfb2
# (variavel MPFB_DATA aponta para mpfb2/src/mpfb/data).
set -euo pipefail
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${1:-$HOME/art/out}"
PY="${2:-$HOME/art/v311/bin/python}"
ANIM_SRC="$REPO/assets/third_party/kaykit_adventurers/Knight.glb"
mkdir -p "$WORK"
for spec in "$REPO"/data/art/characters/*.json; do
  id=$(basename "$spec" .json)
  case "$id" in test_*) continue;; esac
  PYTHONDONTWRITEBYTECODE=1 "$PY" "$REPO/tools/art/build_character.py" "$spec" "$WORK" --anim-src "$ANIM_SRC"
done
