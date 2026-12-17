#!/usr/bin/env bash
# Valida os GLB de assets/characters_realistic com cgltf v1.15 (mesma lib do native/).
# Uso: tools/art/check_all.sh [WORKDIR]   (precisa de gcc e acesso a raw.githubusercontent.com na 1a vez)
set -euo pipefail
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
W="${1:-$HOME/art/cg}"
mkdir -p "$W"
[ -f "$W/cgltf.h" ] || curl -sfL https://raw.githubusercontent.com/jkuhlmann/cgltf/v1.15/cgltf.h -o "$W/cgltf.h"
gcc -O2 -Wall -o "$W/cgltf_check" "$REPO/tools/art/cgltf_check.c" -lm -I"$W"
rc=0
# LOD0: 22 clipes e <25k triangulos; LOD1 (*_lod1.glb): mesma skin, sem animacao
for g in "$REPO"/assets/characters_realistic/*.glb; do
  case "$g" in
    *_lod1.glb) "$W/cgltf_check" "$g" --min-clips 0 --min-joints 53 --max-tris 16000 || rc=1;;
    *) "$W/cgltf_check" "$g" --min-clips 22 --min-joints 53 --max-tris 25000 || rc=1;;
  esac
done
exit $rc
