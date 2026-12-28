#!/usr/bin/env bash
# Builds and runs the comparison of src/native.c with the translated code: check_native.sh <seconds> [pad]
set -euo pipefail
cd "$(dirname "$0")/../../.."
W=$PWD/work/spyro/v V=$PWD/work/spyro/vita
# A generator that keeps the originals too
mkdir -p "$W/keep/src"; rsync -rc "$V/tree/tools" "$V/tree/pgo" "$W/keep/" 2> /dev/null || rsync -rc "$V/tree/tools" "$W/keep/"; cp "$V"/tree/src/{d3d,logic,system,sound,input}.c "$W/keep/src/"
{ grep -oE '^void sub_[0-9A-F]{8}\(void\) \{' spyro/vita/src/native.c | sed 's/^void \(sub_.*\)(void) {/extern void \1_game(void);/'; cat spyro/vita/src/native.c; } > "$W/keep/src/native.new"
if ! cmp -s "$W/keep/src/native.new" "$W/keep/src/native.c" && ! { [ -f "$W/gen-native/.done" ] && diff -q <(grep -oE '^(extern )?void sub_\w+\(void\)' "$W/keep/src/native.new") <(grep -oE '^(extern )?void sub_\w+\(void\)' "$W/keep/src/native.c") > /dev/null; }; then rm -f "$W/gen-native/.done"; fi
mv "$W/keep/src/native.new" "$W/keep/src/native.c"
if [ ! -f "$W/gen-native/.done" ]; then
  mkdir -p "$W/gen-native"
  XBE=$PWD/game/spyro/default.xbe NATIVE=native python3 spyro/vita/pc/gen_pc.py "$W/keep/tools" "$W/genp" "$W/gen-native.new" > "$W/gen-native.log"
  rsync -rc "$W/gen-native.new/" "$W/gen-native/"; rm -r "$W/gen-native.new"; touch "$W/gen-native/.done"
fi
cmake -S spyro/vita/pc -B "$W/build-native" -G Ninja -DNATIVE_CHECK=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DREF="$V/ref" -DGPU_DIR="$W/gpu" \
  -DVITA="$V/tree" -DGENERATED_DIR="$W/gen-native" -DXBOXRECOMP_DIR="$W/xr" > /dev/null
ninja -C "$W/build-native" spyro-pc > "$W/native.log" 2>&1 || { grep -E 'error|undefined' "$W/native.log"; exit 1; }
[ "$1" = 0 ] || BIN=build-native spyro/vita/pc/run.sh "$@"
