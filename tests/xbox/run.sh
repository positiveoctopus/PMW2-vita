#!/usr/bin/env bash
# The Xbox chain on our own XBE: build it, translate it, run it in both memory layouts, compare.
# Needs spyro/fetch.sh first, 32-bit gcc and mingw.
set -euo pipefail
cd "$(dirname "$0")/../.."
W=$PWD/work/xbox_demo
tests/xbox/make_xbe.sh; tests/xbox/translate.sh
bad=0
for b in 64 32; do
  spyro/build_linux.sh "$W/gen" "$W/l$b" $b > "$W/build$b.log" 2>&1 || { tail -20 "$W/build$b.log"; exit 1; }
  (cd "$W"; timeout 30 "./l$b/game" game > "l$b.out" 2> "l$b.log") || { echo "$b bit: interrotto, vedi $W/l$b.log"; bad=1; }
  { cat "$W/expected.txt"; echo "DRAW red 5050 green 5050 blue 66700 other 0 alias 1"
    echo "DEVICES ac97 2 usb 10 pointer 10 apu 1"; echo "DEMO end"; } | diff - "$W/l$b.out" && echo "$b bit: ok" || bad=1
done
exit $bad
