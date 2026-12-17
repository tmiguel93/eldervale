#!/usr/bin/env bash
# E9: bancada de pecas (pack_lab.gd). Uso: tools/shots/run_pack.sh --prefix res://... --names A,B --out nome [--cols 6 --space 5 --yaw 35 --zoom 1 | --struct id]
set -u
cd "$(dirname "$0")/../.."
export XDG_DATA_HOME=$PWD/.tools/xdg/data XDG_CONFIG_HOME=$PWD/.tools/xdg/config XDG_CACHE_HOME=$PWD/.tools/xdg/cache
G=$PWD/.tools/godot-linux/Godot_v4.7.2-stable_linux.x86_64
export SHOT_DIR=$PWD/.tools/scratch/shots; mkdir -p "$SHOT_DIR"
LIBGL_ALWAYS_SOFTWARE=1 timeout 120 xvfb-run -a -s "-screen 0 1280x720x24" "$G" --path . --rendering-driver opengl3 --resolution 1280x720 --script res://tools/shots/pack_lab.gd -- "$@" > "$SHOT_DIR/pack.log" 2>&1
grep -E "\[pack\]|SCRIPT ERROR|^ERROR|Parse Error" "$SHOT_DIR/pack.log" | head -20
