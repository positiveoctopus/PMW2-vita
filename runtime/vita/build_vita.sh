#!/usr/bin/env bash
# PS Vita build: work/vita/pmw2.vpk = the translated game code + the Vita runtime + PMW2_flat.exe (app0:).
# Needs: VitaSDK ($VITASDK/bin in PATH), vitaGL; the translated code (work/c/recompiled.c, see README).
#   runtime/vita/build_vita.sh                  # runtime + link + .vpk
#   PROFILE=1 runtime/vita/build_vita.sh        # sampling build in work/vita-profile
#   TEST=1 runtime/vita/build_vita.sh           # in work/vita-test: reads test_env.txt (see host_test_vita.c), for Vita3K
#   PGO=gen runtime/vita/build_vita.sh          # in work/vita-pgo: also counts what runs; the normal build uses the
#                                               # counts in work/pgo/*.gcda when they are there (tools/pmw2/pgo_unpack.py)
#   GPU_VERTICES=0 runtime/vita/build_vita.sh   # lights computed by the CPU (slower)
#   REBUILD_GUEST=1 runtime/vita/build_vita.sh  # also recompiles the game code (~10 min on 4 cores)
set -euo pipefail
cd "$(dirname "$0")/../.."
export VITASDK="${VITASDK:-$HOME/vitasdk}"
export PATH="$VITASDK/bin:$PATH"
CC="arm-vita-eabi-gcc"
OUT=work/vita
GUEST_SRC=work/c/split
PROFILE_CFLAGS=
if [ "${PROFILE:-0}" = "1" ]; then
  OUT=work/vita-profile
  PROFILE_CFLAGS=-DPMW2_PROFILE
fi
PGO_DIR=work/pgo
SHARED_OBJ=
if [ "${PGO:-}" = "gen" ]; then
  OUT=work/vita-pgo
  PROFILE_CFLAGS="-DPMW2_TEST -DPGO_GEN"
elif [ "${TEST:-0}" = "1" ]; then             # the normal build's game code, with a test runtime
  OUT=work/vita-test
  PROFILE_CFLAGS=-DPMW2_TEST
  SHARED_OBJ=work/vita/obj
fi
VINC=$OUT/inc
OBJ=$OUT/obj
mkdir -p "$OBJ" "$VINC"
if [ -z "$PROFILE_CFLAGS" ]; then PROFILE_CFLAGS=-DGAME_STACK_SAMPLES; fi      # samples.bin: where the game's time goes
# r9 = game memory, r10 = the thread's x86 register block, in all code (gen_recomp_cpu.py)
CFLAGS="-O2 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fwrapv -fno-strict-aliasing $PROFILE_CFLAGS -include $VINC/recomp_cpu_reg.h"
GUESTFLAGS="-DRECOMP_FP_NEVER_PC24 -DRECOMP_LEAN_ICALL -fno-tree-slp-vectorize -fstrict-aliasing -include $VINC/guest_attrs.h -include work/gen/missing_decls.h -w"
RTFLAGS="-Wall -Wno-unused-function -Wno-format -Wno-unused-variable"
if [ "${GPU_VERTICES:-1}" = "1" ]; then
  RTFLAGS="$RTFLAGS -DPMW2_GPU_VERTICES"
fi
INC="-I $VINC -I runtime/common -I runtime/port -I runtime/pmw2 -I runtime/vita -I tools/research/xboxrecomp/templates/runtime"
python3 -I runtime/vita/gen_recomp_cpu.py tools/research/xboxrecomp/templates/runtime/recomp_types.h $VINC runtime/vita/hot_functions.txt
python3 -I tools/pmw2/gen_patch_imports.py work/PMW2_flat.exe.imports.json work/gen/patch_imports.c
python3 -I tools/pmw2/apply_overrides.py runtime/pmw2/overrides.txt "$GUEST_SRC"
# x87 stack in local variables, in the whole game
python3 -I tools/pe2xrecomp/x87_regs.py "$GUEST_SRC"
python3 -I tools/pmw2/clear_vertex_scratch.py "$GUEST_SRC"
python3 -I tools/pmw2/skip_empty_lists.py "$GUEST_SRC"
if [ "${PROFILE:-0}" = "1" ]; then
  python3 -I tools/pe2xrecomp/prof_marks.py "$GUEST_SRC" "$OUT/split"
  GUEST_SRC=$OUT/split
fi
# Flags that come from the counts of a PGO=gen run, for one source file
pgo_flags() {
  local counts=$PGO_DIR/$(basename "$1" .c).gcda
  if [ "${PGO:-}" = "gen" ]; then
    echo "-fprofile-arcs -fprofile-update=single -fprofile-info-section=gcov_infos"
  elif [ "${PGO:-}" != "off" ] && [ -f "$counts" ]; then
    echo "-fprofile-use=$counts -fprofile-partial-training -Wno-missing-profile -Wno-coverage-mismatch" \
         "-fno-tree-vectorize -fno-unroll-loops -fno-peel-loops"
  fi
}
export -f pgo_flags
export PGO PGO_DIR
GUEST_CHANGED=()
[ -n "$SHARED_OBJ" ] || for c in "$GUEST_SRC"/part_*.c; do
  o=$OBJ/$(basename "$c" .c).o
  if [ "${REBUILD_GUEST:-0}" = "1" ] || [ "$c" -nt "$o" ]; then
    GUEST_CHANGED+=("$c")
  fi
done
if [ "${#GUEST_CHANGED[@]}" -ne 0 ]; then
  echo "game code for ARM (parallel): ${#GUEST_CHANGED[@]} source files"
  printf '%s\0' "${GUEST_CHANGED[@]}" | xargs -0 -P "$(nproc)" -I{} bash -c \
    'b=$(basename "$1" .c); exec '"$CC $CFLAGS $GUESTFLAGS $INC"' $(pgo_flags "$1") -c "$1" -o '"$OBJ"'/"$b.o"' sh {}
fi
[ -z "$SHARED_OBJ" ] || cp -p $SHARED_OBJ/part_*.o $SHARED_OBJ/dispatch_table.o $SHARED_OBJ/missing_stubs.o "$OBJ/"
[ -n "$SHARED_OBJ" ] || for c in dispatch_table missing_stubs; do
  if [ "${REBUILD_GUEST:-0}" = "1" ] || [ "work/gen/$c.c" -nt "$OBJ/$c.o" ]; then
    $CC $CFLAGS $GUESTFLAGS $INC -c "work/gen/$c.c" -o "$OBJ/$c.o"
  fi
done
echo "runtime..."
rm -f $OBJ/rt_*.o $OBJ/pad_size
RT="runtime/common/host_runtime.c runtime/common/host_heap.c runtime/common/host_dsound.c
    runtime/port/host_port_main.c runtime/port/host_port_imports.c runtime/port/host_port_kernel32.c
    runtime/port/host_port_files.c runtime/port/host_port_user32.c runtime/port/host_port_system.c
    runtime/port/host_port_dinput8.c runtime/port/host_port_net.c
    runtime/pmw2/host_pmw2.c runtime/pmw2/host_pmw2_input.c runtime/pmw2/host_pmw2_prompts.c runtime/pmw2/host_d3d9.c runtime/pmw2/gen_d3d9_stubs.c runtime/pmw2/host_d3d9_gl.c runtime/pmw2/host_d3d9_gpu_vertices.c runtime/pmw2/host_pmw2_ogg.c runtime/pmw2/host_pmw2_fastload.c runtime/pmw2/host_pmw2_fastmath.c runtime/pmw2/host_pmw2_bink.c runtime/pmw2/host_pmw2_bik.c
    runtime/vita/host_os_vita.c runtime/vita/host_pad_vita.c runtime/vita/host_vita_main.c
    runtime/vita/cpu_placement.c
    runtime/vita/host_emutls_vita.c runtime/vita/host_audio_vita.c runtime/vita/host_gfx_vita.c runtime/vita/host_profile_vita.c runtime/vita/host_test_vita.c
    work/gen/patch_imports.c"
bash tools/pmw2/build_ffmpeg_bink.sh vita
INC="$INC -I work/ffmpeg/vita/include"
for f in $RT; do
  $CC $CFLAGS $INC $RTFLAGS -c $f -o $OBJ/rt_$(basename $f .c).o
done
echo "link..."
GCOV_LIB=
[ "${PGO:-}" != "gen" ] || GCOV_LIB=-lgcov
LIBS="$GCOV_LIB -Lwork/ffmpeg/vita/lib -lavformat -lavcodec -lavutil -lvorbisfile -lvorbis -logg -lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -lSceShaccCg_stub -ltaihen_stub -lSceKernelDmacMgr_stub \
    -lSceGxm_stub -lSceDisplay_stub -lSceCommonDialog_stub -lSceAppMgr_stub -lSceAppUtil_stub -lSceCtrl_stub \
    -lSceLibKernel_stub -lSceSysmem_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub \
    -lSceIofilemgr_stub -lSceRtc_stub -lScePower_stub -lSceAudio_stub -lSceTouch_stub -lSceAvPlayer_stub_weak -lSceSysmodule_stub \
    -lkubridge_stub_weak -lstdc++ \
    -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -lc"
$CC -Wl,-q -o $OUT/pmw2.elf $OBJ/rt_*.o $OBJ/part_*.o $OBJ/dispatch_table.o $OBJ/missing_stubs.o $LIBS
# vita-elf-create needs ~3.6 KB free after the code segment, before the data segment's page: when the code ends
# too close to a 4 KB boundary, pad .rodata so the code segment ends on a boundary, then link again.
for pass in 1 2; do
  end=$(arm-vita-eabi-readelf -lW $OUT/pmw2.elf | awk '$1=="LOAD" && $7=="R" && $8=="E" {print $2, $5}' | head -1 | \
        while read va sz; do echo $(( (va + sz) % 4096 )); done)
  if [ $(( 4096 - end )) -ge 3840 ] || [ "$end" = "0" ]; then break; fi
  pad=$(( 4096 - end + $(cat $OBJ/pad_size 2>/dev/null || echo 0) ))
  echo "code segment ends $((4096 - end)) bytes before the data page: padding .rodata by $pad bytes"
  echo $pad > $OBJ/pad_size
  echo "__attribute__((used)) const unsigned char pmw2_segment_pad[$pad] = {1};" > $OBJ/pad.c
  $CC -c $OBJ/pad.c -o $OBJ/rt_zpad.o
  $CC -Wl,-q -o $OUT/pmw2.elf $OBJ/rt_*.o $OBJ/part_*.o $OBJ/dispatch_table.o $OBJ/missing_stubs.o $LIBS
done
arm-vita-eabi-size $OUT/pmw2.elf
echo ".vpk..."
vita-elf-create $OUT/pmw2.elf $OUT/pmw2.velf > /dev/null
vita-make-fself -c $OUT/pmw2.velf $OUT/eboot.bin > /dev/null
# LiveArea artwork from SteamGridDB (needs Pillow and network the first time); plain images without it.
python3 -I tools/pmw2/make_livearea.py "$OUT/sce_sys" work/livearea \
  || python3 -I tools/vita_gates/make_placeholder_assets.py "$OUT/sce_sys"
vita-mksfoex -s TITLE_ID=PMW200001 -s APP_VER=01.00 -d ATTRIBUTE2=12 "Pac-Man World 2" $OUT/param.sfo
EXTRA_VPK_ARGS=()
if [ "${PMW2_BUNDLE_FLAT_EXE:-0}" = "1" ] && [ -f work/PMW2_flat.exe ]; then
  EXTRA_VPK_ARGS+=(-a work/PMW2_flat.exe=PMW2_flat.exe)
fi
vita-pack-vpk -s $OUT/param.sfo -b $OUT/eboot.bin \
  -a "$OUT/sce_sys/icon0.png=sce_sys/icon0.png" \
  -a "$OUT/sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png" \
  -a "$OUT/sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png" \
  -a "$OUT/sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml" \
  "${EXTRA_VPK_ARGS[@]}" \
  $OUT/pmw2.vpk > /dev/null
python3 tools/vita_gates/check_vpk.py $OUT/pmw2.vpk
if [ "${PMW2_BUNDLE_FLAT_EXE:-0}" != "1" ]; then
  python3 tools/vita_gates/check_vpk_contents.py $OUT/pmw2.vpk
fi
ls -la $OUT/eboot.bin $OUT/pmw2.vpk
