#!/bin/bash
# One copy of the game with no screen, driven by ACR_KEYS, one picture out.
#   tools/headless/shot.sh <import folder> <home folder> <out.bmp> <shot ms> <keys> [WxH] [game args...]
# Example (split screen, both hubs, player 2 opens MISSIONS):
#   W=wait,wait,wait,wait,wait,wait,wait,wait,wait,wait
#   tools/headless/shot.sh ~/import /tmp/h1 /tmp/s.bmp 12000 "$W,left,left,wait,ok,wait,2right,2ok" 1280x720
# Needs Mesa's software GL. LP_NUM_THREADS=0 matters: llvmpipe's worker
# threads can hang in a container. Keys start counting about 5 s in (the
# first loading card eats presses), so begin with ten "wait"s. "2ok" is
# player 2's press. The game exits after the picture (a BMP).
# ACR_SHOT_KILL=120 lets a long run live past the usual 90 s.
imp=$1; home=$2; out=$3; ms=$4; keys=$5; win=${6:-640x480}; shift 6
mkdir -p "$home"
exec env SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=0 SDL_AUDIODRIVER=dummy HOME="$home" \
  ACR_WINDOW="$win" ACR_SHOT="$out" ACR_SHOT_MS="$ms" ACR_KEYS="$keys" \
  timeout -s KILL ${ACR_SHOT_KILL:-90} "$(dirname "$0")/../../build/armored-corer" "$imp" "$@"
