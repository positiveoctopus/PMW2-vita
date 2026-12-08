#!/usr/bin/env bash
# PS Vita build: work/vita/pmw2.vpk = the translated game code + the Vita runtime + PMW2_flat.exe (app0:).
# Needs: VitaSDK ($VITASDK/bin in PATH), vitaGL; the translated code (work/c/recompiled.c, see README).
#   runtime/vita/build_vita.sh                  # runtime + link + .vpk
#   REBUILD_GUEST=1 runtime/vita/build_vita.sh  # also recompiles the game code (~10 min on 4 cores)
set -euo pipefail
cd "$(dirname "$0")/../.."
export VITASDK="${VITASDK:-$HOME/vitasdk}"
export PATH="$VITASDK/bin:$PATH"
CC="arm-vita-eabi-gcc"
VINC=work/vita/inc
OBJ=work/vita/obj
OUT=work/vita
mkdir -p $OBJ $VINC
# r9 = game memory, r10 = the thread's x86 register block, in all code (gen_recomp_cpu.py)
CFLAGS="-O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fwrapv -fno-strict-aliasing -include $VINC/recomp_cpu_reg.h"
GUESTFLAGS="-fstrict-aliasing -include $VINC/guest_attrs.h -include work/gen/missing_decls.h -w"
RTFLAGS="-Wall -Wno-unused-function -Wno-format -Wno-unused-variable"
INC="-I $VINC -I runtime/common -I runtime/port -I runtime/pmw2 -I runtime/vita -I tools/research/xboxrecomp/templates/runtime"
python3 -I runtime/vita/gen_recomp_cpu.py tools/research/xboxrecomp/templates/runtime/recomp_types.h $VINC
python3 -I tools/pmw2/gen_patch_imports.py work/PMW2_flat.exe.imports.json work/gen/patch_imports.c
python3 -I tools/pmw2/apply_overrides.py runtime/pmw2/overrides.txt work/c/split
if [ "${REBUILD_GUEST:-0}" = "1" ] || [ ! -f $OBJ/dispatch_table.o ]; then
  echo "game code for ARM (parallel)..."
  ls work/c/split/part_*.c | xargs -P "$(nproc)" -I{} sh -c \
    'b=$(basename {} .c); '"$CC $CFLAGS $GUESTFLAGS $INC"' -c {} -o '"$OBJ"'/$b.o || echo "FAIL $b"'
  $CC $CFLAGS $GUESTFLAGS $INC -c work/gen/dispatch_table.c -o $OBJ/dispatch_table.o
  $CC $CFLAGS $GUESTFLAGS $INC -c work/gen/missing_stubs.c -o $OBJ/missing_stubs.o
fi
for c in work/c/split/part_*.c; do
  o=$OBJ/$(basename $c .c).o
  if [ "$c" -nt "$o" ]; then echo "game code: $c changed"; $CC $CFLAGS $GUESTFLAGS $INC -c $c -o $o & fi
done
wait
echo "runtime..."
rm -f $OBJ/rt_*.o
RT="runtime/common/host_runtime.c runtime/common/host_heap.c runtime/common/host_dsound.c
    runtime/port/host_port_main.c runtime/port/host_port_imports.c runtime/port/host_port_kernel32.c
    runtime/port/host_port_files.c runtime/port/host_port_user32.c runtime/port/host_port_system.c
    runtime/port/host_port_dinput8.c runtime/port/host_port_net.c
    runtime/pmw2/host_pmw2.c runtime/pmw2/host_pmw2_input.c runtime/pmw2/host_d3d9.c runtime/pmw2/gen_d3d9_stubs.c runtime/pmw2/host_d3d9_gl.c runtime/pmw2/host_pmw2_ogg.c
    runtime/vita/host_os_vita.c runtime/vita/host_pad_vita.c runtime/vita/host_vita_main.c
    runtime/vita/host_emutls_vita.c runtime/vita/host_audio_vita.c runtime/vita/host_gfx_vita.c runtime/vita/host_profile_vita.c
    work/gen/patch_imports.c"
for f in $RT; do
  $CC $CFLAGS $INC $RTFLAGS -c $f -o $OBJ/rt_$(basename $f .c).o
done
echo "link..."
$CC -Wl,-q -o $OUT/pmw2.elf $OBJ/rt_*.o $OBJ/part_*.o $OBJ/dispatch_table.o $OBJ/missing_stubs.o \
    -lvorbisfile -lvorbis -logg -lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -lSceShaccCg_stub -ltaihen_stub -lSceKernelDmacMgr_stub \
    -lSceGxm_stub -lSceDisplay_stub -lSceCommonDialog_stub -lSceAppMgr_stub -lSceAppUtil_stub -lSceCtrl_stub \
    -lSceLibKernel_stub -lSceSysmem_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub \
    -lSceIofilemgr_stub -lSceRtc_stub -lScePower_stub -lSceAudio_stub -lSceTouch_stub -lstdc++ \
    -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -lc
arm-vita-eabi-size $OUT/pmw2.elf
echo ".vpk..."
vita-elf-create $OUT/pmw2.elf $OUT/pmw2.velf > /dev/null
vita-make-fself -c $OUT/pmw2.velf $OUT/eboot.bin > /dev/null
vita-mksfoex -s TITLE_ID=PMW200001 -d ATTRIBUTE2=12 "Pac-Man World 2" $OUT/param.sfo
vita-pack-vpk -s $OUT/param.sfo -b $OUT/eboot.bin -a work/PMW2_flat.exe=PMW2_flat.exe $OUT/pmw2.vpk > /dev/null
ls -la $OUT/eboot.bin $OUT/pmw2.vpk
