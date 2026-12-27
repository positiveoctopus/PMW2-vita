#!/usr/bin/env bash
# Builds our own test XBE and its expected values: work/xbox_demo/game/{default.xbe,level.txt}, work/xbox_demo/expected.txt
set -euo pipefail
cd "$(dirname "$0")/../.."
W=work/xbox_demo
mkdir -p $W/game
printf 'un livello di prova\nseconda riga\n' > $W/game/level.txt
C="-O1 -march=pentium3 -mfpmath=sse -fno-builtin -Wall"
i686-w64-mingw32-gcc $C -fno-tree-loop-distribute-patterns -mno-stack-arg-probe -nostdlib -Wl,--no-insert-timestamp \
  -Wl,--disable-dynamicbase -Wl,--image-base,0x20000 -Wl,-e,__start -mconsole tests/xbox/demo.c -o $W/demo.pe -lgcc
python3 -I tests/xbox/xbe.py $W/demo.pe $W/game/default.xbe
gcc -m32 $C -DNATIVE tests/xbox/demo.c -o $W/native -lm
(cd $W/game && ../native) > $W/expected.txt
