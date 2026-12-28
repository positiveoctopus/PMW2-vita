#!/usr/bin/env bash
# See cost.c. Usage: arm/cost.sh <CMake folder of a Vita build without LTO and natives, for the translated functions>
set -euo pipefail
cd "$(dirname "$0")"
OLD=$(cd "$1" && pwd) T=$PWD/../../../../work/spyro/vita/tree GEN=$PWD/../../../../work/spyro/v/gen-vita
O=$(mktemp -d); trap 'rm -r "$O"' EXIT
VITA="$VITASDK/bin/arm-vita-eabi-gcc -DRECOMP_NO_PROF_HOOKS -I$T/inc/vgl -I$T/inc -I$T/src -I$T/ext/include -I$T/ext/src -I$T/ext/src/kernel -I$T/ext/src/platform -I$GEN
 -std=gnu11 -ffixed-r9 -DRECOMP_CTX_REG -DDAH2_RELEASE -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -fno-strict-aliasing -fsigned-char -fno-math-errno -DRECOMP_MEM_PLAIN -DNDEBUG -w -O3"
$VITA -c cost_vita.c -o "$O/enter.o"; $VITA -c "$T/src/native.c" -o "$O/new.o"
arm-linux-gnueabihf-gcc -w -O1 -mcpu=cortex-a9 -mfpu=neon -mthumb -I. -c cost.c -o "$O/main.o"
L="-static -Wl,--unresolved-symbols=ignore-all -Wl,--no-warn-mismatch -Wl,-z,muldefs"
arm-linux-gnueabihf-gcc "$O/main.o" "$O/enter.o" "$O/new.o" $L -lm -o "$O/new" 2> /dev/null
arm-linux-gnueabihf-gcc "$O/main.o" "$O/enter.o" $(find "$OLD" -path '*game.dir*' -name 'recomp_0*.c.obj' | sort) $L -lm -o "$O/old" 2> /dev/null
count() { qemu-arm-static -one-insn-per-tb -d exec,nochain "$O/$1" $2 40 ${3:-} 2>&1 > /dev/null | grep -c '^Trace' || true; }
i=0
for f in $(sed -n 's/^#define ALL//p' cost.c | grep -oE '[0-9A-F]{8}'); do
  ( a=$(count old $i) b=$(count new $i) n=$(count new $i none)
    # (one that needs the rest of the game stops before its end)
    qemu-arm-static "$O/old" $i 40 2> /dev/null && a="$(((a - n) / 40)) instructions" || a="not measured"
    echo "sub_$f: $a, now $(((b - n) / 40))" ) &
  i=$((i + 1)); [ $((i % 3)) != 0 ] || wait
done
wait
