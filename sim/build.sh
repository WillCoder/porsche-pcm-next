#!/bin/bash
set -e
cd "$(dirname "$0")/.."

mkdir -p build
EXTRA=""
if [ "${1:-}" = "--with-hello" ]; then
  EXTRA="-DNIMO_EXAMPLE_HELLO"
fi

cc -O2 -Wall -Wno-unused-function -DSTUDIO_FONT_EXTERNAL $EXTRA \
  -o build/pcm_next_sim sim/sim_main.c -lm

echo "Built build/pcm_next_sim"
