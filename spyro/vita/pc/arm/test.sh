#!/usr/bin/env bash
# See test.c. Needs gcc-arm-linux-gnueabihf and qemu-user-static: arm/test.sh [cases]
set -euo pipefail
cd "$(dirname "$0")"
O=$(mktemp -d); trap 'rm -r "$O"' EXIT
CC="arm-linux-gnueabihf-gcc -w -std=gnu11 -O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -fno-strict-aliasing -fno-math-errno -fsigned-char -fwrapv -I."
for k in neon plain; do
  $CC $([ $k = neon ] || echo -U__ARM_NEON) -c ../../src/native.c -o "$O/$k.o"
  arm-linux-gnueabihf-nm "$O/$k.o" | awk '$2 == "T" { print $3, "'$k'_" $3 }' > "$O/names"
  arm-linux-gnueabihf-objcopy --redefine-syms="$O/names" "$O/$k.o"
done
$CC -c test.c -o "$O/test.o"
$CC -static "$O"/*.o -lm -Wl,--unresolved-symbols=ignore-all -o "$O/test"
qemu-arm-static "$O/test" "$@"
