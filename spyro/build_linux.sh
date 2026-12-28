#!/usr/bin/env bash
# Linux test program from a translated XBE.
#   [MMIO_FUNCTIONS="..."] spyro/build_linux.sh <gen dir> <output dir> [64 | 32]
# 64: the runtime's normal memory layout. 32: the compact window the Vita needs.
set -euo pipefail
cd "$(dirname "$0")/.."
R=work/spyro/xboxrecomp; GEN=$1; OUT=$2; BITS=${3:-32}
F="-std=gnu11 -O1 -g -fwrapv -fno-strict-aliasing -w -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DXBOX_MMIO_CALLS -D_FILE_OFFSET_BITS=64"
if [ "$BITS" = 32 ]; then M="-m32 -msse2 -mfpmath=sse"; F="$F -DXBOX_COMPACT_WINDOW"; else M=-m64; fi
I="-I $GEN -I spyro/host -I $R/src -I $R/src/kernel -I $R/src/platform -I $R/src/apu -I $R/src/nv2a -I $R/include -I $R/templates/runtime"
cmp -s $R/templates/runtime/recomp_types.h "$GEN/recomp_types.h" || cp $R/templates/runtime/recomp_types.h "$GEN/recomp_types.h"
python3 -I spyro/mmio_calls.py "$GEN" ${MMIO_FUNCTIONS:-}
mkdir -p "$OUT/obj"
SRC="$R/src/platform/win32_compat.c $R/src/platform/host_time.c $R/src/platform/recomp_exit_hook.c $(ls $R/src/kernel/*.c $R/src/usb/*.c)
     $R/src/apu/apu_core.c $R/src/apu/apu_vp.c $R/src/apu/apu_dsp.c $R/src/apu/apu_mmio_hook.c $R/src/apu/apu_wav.c $R/src/input/input_map.c
     $(ls "$GEN"/*.c spyro/host/*.c)"
# Only what changed; a changed header rebuilds everything.
if [ -n "$(find "$R/src" "$R/templates/runtime" spyro/host "$GEN" spyro/build_linux.sh \( -name '*.h' -o -name build_linux.sh \) -newer "$OUT/obj/.stamp" 2>/dev/null)" ] || [ ! -f "$OUT/obj/.stamp" ]; then
  rm -f "$OUT"/obj/*.o
fi
touch "$OUT/obj/.new"
for c in $SRC; do o="$OUT/obj/$(basename "$c" .c).o"; [ -f "$o" ] && [ ! "$c" -nt "$o" ] || echo "$c"; done |
  xargs -r -P "$(nproc)" -I{} sh -c "case {} in */nv2a_*) O=-O3;; *) O=;; esac; gcc $M $F \$O $I -c {} -o '$OUT/obj/'\$(basename {} .c).o"
mv "$OUT/obj/.new" "$OUT/obj/.stamp"
gcc $M -rdynamic -o "$OUT/game" "$OUT"/obj/*.o -lpthread -lm -ldl -lrt
echo "pronto: $OUT/game"
