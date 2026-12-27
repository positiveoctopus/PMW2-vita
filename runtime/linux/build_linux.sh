#!/bin/sh
# Linux test build (32-bit, like the Vita): work/linux/pmw2_linux
#   needs: gcc-multilib; the translated code in work/c/recompiled.c (see README)
# OPT=-O1 by default (faster to build); REBUILD_GUEST=1 recompiles the game code.
set -e
cd "$(dirname "$0")/../.."
OPT=${OPT:--O1}
CC="gcc -m32 -msse2 -mfpmath=sse"
X=tools/research/xboxrecomp/templates/runtime
INC="-I runtime/common -I runtime/port -I runtime/pmw2 -I $X"
OBJ=work/linux/obj
mkdir -p $OBJ work/gen
if [ ! -d work/c/split ] || [ work/c/recompiled.c -nt work/c/split/index.json ]; then
  rm -rf work/c/split
  python3 -I tools/pe2xrecomp/split_c.py work/c/recompiled.c work/c/split
  python3 -I tools/pe2xrecomp/gen_tables.py work/c/split work/gen
  REBUILD_GUEST=1
fi
python3 -I tools/pmw2/apply_overrides.py runtime/pmw2/overrides.txt work/c/split
python3 -I tools/pe2xrecomp/x87_regs.py work/c/split
python3 -I tools/pmw2/clear_vertex_scratch.py work/c/split
python3 -I tools/pmw2/skip_empty_lists.py work/c/split
python3 -I tools/pmw2/gen_patch_imports.py work/PMW2_flat.exe.imports.json work/gen/patch_imports.c
GUESTFLAGS="-DRECOMP_FP_NEVER_PC24 $OPT -fwrapv -fno-strict-aliasing -w -include work/gen/missing_decls.h"
if [ "${REBUILD_GUEST:-0}" = "1" ] || [ ! -f $OBJ/dispatch_table.o ]; then
  echo "game code (parallel)..."
  ls work/c/split/part_*.c | xargs -P "$(nproc)" -I{} sh -c \
    "$CC $GUESTFLAGS $INC -c {} -o $OBJ/\$(basename {} .c).o || echo FAIL {}"
  $CC $GUESTFLAGS $INC -c work/gen/dispatch_table.c -o $OBJ/dispatch_table.o
  $CC $GUESTFLAGS $INC -c work/gen/missing_stubs.c -o $OBJ/missing_stubs.o
fi
for c in work/c/split/part_*.c; do
  o=$OBJ/$(basename $c .c).o
  if [ "$c" -nt "$o" ]; then echo "game code: $c changed"; $CC $GUESTFLAGS $INC -c $c -o $o & fi
done
wait
RT="runtime/common/host_runtime.c runtime/common/host_heap.c runtime/common/host_dsound.c
    runtime/port/host_port_main.c runtime/port/host_port_imports.c runtime/port/host_port_kernel32.c
    runtime/port/host_port_files.c runtime/port/host_port_user32.c runtime/port/host_port_system.c
    runtime/port/host_port_dinput8.c runtime/port/host_port_net.c runtime/port/host_port_media.c
    runtime/pmw2/host_pmw2.c runtime/pmw2/host_pmw2_input.c runtime/pmw2/host_pmw2_prompts.c runtime/pmw2/host_d3d9.c runtime/pmw2/gen_d3d9_stubs.c runtime/pmw2/host_d3d9_gl.c runtime/pmw2/host_pmw2_ogg.c runtime/pmw2/host_pmw2_fastload.c runtime/pmw2/host_pmw2_fastmath.c runtime/pmw2/host_pmw2_bink.c runtime/pmw2/host_pmw2_bik.c runtime/linux/host_gfx_linux.c
    runtime/linux/host_os_linux.c runtime/linux/host_linux_main.c runtime/linux/host_profile_linux.c runtime/linux/host_audio_linux.c work/gen/patch_imports.c"
bash tools/pmw2/build_ffmpeg_bink.sh linux
INC="$INC -I work/ffmpeg/linux/include"
for f in $RT; do
  $CC -O1 -g -Wall -Wno-unused-function -Wno-format -Wno-unused-variable $INC -c $f -o $OBJ/rt_$(basename $f .c).o
done
$CC -o work/linux/pmw2_linux $OBJ/rt_*.o $OBJ/part_*.o $OBJ/dispatch_table.o $OBJ/missing_stubs.o work/ffmpeg/linux/lib/libavformat.a work/ffmpeg/linux/lib/libavcodec.a work/ffmpeg/linux/lib/libavutil.a -lvorbisfile -lvorbis -logg -lpthread -lm -L/usr/lib/i386-linux-gnu -l:libOSMesa.so.8
echo "built work/linux/pmw2_linux"
