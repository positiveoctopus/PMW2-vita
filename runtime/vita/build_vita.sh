#!/usr/bin/env bash
# Construit work/pes5/vita/pes5.vpk : le code traduit de PES5 + le runtime hôte Vita.
# Prérequis : VitaSDK (env.sh), work/pes5/c/split/part_*.c et work/pes5/gen/* (comme pour le PC).
# Usage (depuis la racine du projet, dans Git Bash) :
#   bash runtime/vita/build_vita.sh                  # runtime + édition de liens + .vpk
#   REBUILD_GUEST=1 bash runtime/vita/build_vita.sh  # recompile aussi les 51 lots du jeu (~6 min)
#   PROFIL=1 bash runtime/vita/build_vita.sh          # version de profil, dans des dossiers à part :
#     C marqué par tools/pe2xrecomp/prof_marks.py (work/pes5/c/split_profil), objets dans
#     work/pes5/obj_vita_profil, eboot dans work/pes5/vita_profil ; profil.txt sur la Vita
#     (runtime/vita/host_profile_vita.c). La version normale n'est pas touchée.
set -euo pipefail
cd "$(dirname "$0")/../.."
source ./env.sh >/dev/null
SPLIT=work/pes5/c/split
PROFDEF=""
if [ "${PROFIL:-0}" = "1" ]; then
  tools/venv/Scripts/python.exe -I tools/pe2xrecomp/prof_marks.py work/pes5/c/split work/pes5/c/split_profil
  SPLIT=work/pes5/c/split_profil
  PROFDEF="-DPES5_PROFIL"
  REBUILD_GUEST=1
fi

CC="arm-vita-eabi-gcc"
# -fwrapv / -fno-strict-aliasing : le code traduit calcule en entiers non signés et lit la
# mémoire du jeu par des conversions de pointeurs.
# r9 et r10 sont réservés dans tout le code (mémoire du jeu, registres x86 du thread) :
# voir gen_recomp_cpu.py. Changer ces options impose REBUILD_GUEST=1.
VINC=work/pes5/gen/vita_inc
CFLAGS="-O2 -mtune=cortex-a9 -fwrapv -fno-strict-aliasing -include $VINC/recomp_cpu_reg.h $PROFDEF"
# Code traduit seulement : -fstrict-aliasing laisse GCC garder les registres x86 dans de
# vrais registres (toute la mémoire du jeu passe par des accès volatile, voir gen_recomp_cpu.py).
GUESTFLAGS="-fstrict-aliasing -include $VINC/guest_attrs.h"
RTFLAGS="-Wall -Wno-unused-function -Wno-format"
INC="-I $VINC -I runtime/common -I runtime/port -I runtime/vita -I tools/research/xboxrecomp/templates/runtime"
OBJ=work/pes5/obj_vita${PROFDEF:+_profil}
OUT=work/pes5/vita${PROFDEF:+_profil}
mkdir -p $OBJ $OUT
tools/venv/Scripts/python.exe -I runtime/vita/gen_recomp_cpu.py \
  tools/research/xboxrecomp/templates/runtime/recomp_types.h $VINC

if [ "${REBUILD_GUEST:-0}" = "1" ] || [ ! -f $OBJ/dispatch_table.o ]; then
  echo "Lots du jeu pour ARM (parallèle)..."
  ls $SPLIT/part_*.c | xargs -P 12 -I{} sh -c \
    'b=$(basename {} .c); '"$CC $CFLAGS $GUESTFLAGS"' -w '"$INC"' -include work/pes5/gen/missing_decls.h -c {} -o '"$OBJ"'/$b.o || echo "ÉCHEC $b"'
  $CC $CFLAGS $GUESTFLAGS -c $INC work/pes5/gen/dispatch_table.c -o $OBJ/dispatch_table.o
  $CC $CFLAGS $GUESTFLAGS -c $INC work/pes5/gen/missing_stubs.c -o $OBJ/missing_stubs.o
fi

echo "Runtime hôte (commun + couche portable + Vita)..."
rm -f $OBJ/rt_*.o
for f in host_runtime host_heap host_native host_dsound host_dmusic host_dmsynth; do
  $CC $CFLAGS $INC $RTFLAGS -c runtime/common/$f.c -o $OBJ/rt_$f.o
done
tools/venv/Scripts/python.exe -I tools/pe2xrecomp/gen_com_stubs.py \
  tools/venv/Lib/site-packages/ziglang/lib/libc/include/any-windows-any runtime/port/gen_d3d8_stubs.c d3d8 > /dev/null
tools/venv/Scripts/python.exe -I tools/pe2xrecomp/gen_com_stubs.py   tools/venv/Lib/site-packages/ziglang/lib/libc/include/any-windows-any runtime/port/gen_dmusic_stubs.c dmusic > /dev/null
for f in host_port_imports host_port_kernel32 host_port_files host_port_user32 host_port_system host_port_d3d8 \
         host_port_d3d8_dev host_port_d3d8_shader gen_d3d8_stubs gen_dmusic_stubs host_port_dinput8 host_port_net host_port_settings host_port_main; do
  $CC $CFLAGS $INC $RTFLAGS -c runtime/port/$f.c -o $OBJ/rt_$f.o
done
for f in host_os_vita host_pad_vita host_vita_main host_emutls_vita host_audio_vita host_profile_vita; do
  $CC $CFLAGS $INC $RTFLAGS -c runtime/vita/$f.c -o $OBJ/rt_$f.o
done

ENTRY_C=$(grep -l '^void xbe_entry_point(void)$' $SPLIT/part_*.c)
ENTRY=$(basename "$ENTRY_C" .c)
echo "Lot du point d'entrée ($ENTRY) avec le crochet WinMain..."
$CC $CFLAGS $GUESTFLAGS -w $INC -include work/pes5/gen/missing_decls.h -Dsub_00401010=host_winmain_hook \
    -c "$ENTRY_C" -o $OBJ/entry_hooked.o

echo "Édition de liens..."
OBJS=$(ls $OBJ/part_*.o | grep -v "${ENTRY}\.o\$")
$CC -Wl,-q -o $OUT/pes5.elf $OBJ/rt_*.o $OBJ/entry_hooked.o $OBJS $OBJ/dispatch_table.o $OBJ/missing_stubs.o \
    -lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -lSceShaccCg_stub -ltaihen_stub -lSceKernelDmacMgr_stub \
    -lSceGxm_stub -lSceDisplay_stub -lSceCommonDialog_stub -lSceAppMgr_stub -lSceAppUtil_stub -lSceCtrl_stub \
    -lSceLibKernel_stub -lSceSysmem_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub \
    -lSceIofilemgr_stub -lSceRtc_stub -lScePower_stub -lSceAudio_stub -lSceTouch_stub -lstdc++ -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -lc
arm-vita-eabi-size $OUT/pes5.elf

echo "Paquet .vpk..."
vita-elf-create $OUT/pes5.elf $OUT/pes5.velf > /dev/null
vita-make-fself -c $OUT/pes5.velf $OUT/eboot.bin > /dev/null
vita-mksfoex -s TITLE_ID=PESV00005 -d ATTRIBUTE2=12 "ProEvoSoccer5" $OUT/param.sfo
tools/venv/Scripts/python.exe -I runtime/vita/make_livearea.py $OUT/sce_sys game/PES5.exe game/livearea_fond.png
vita-pack-vpk -s $OUT/param.sfo -b $OUT/eboot.bin \
  -a $OUT/sce_sys/icon0.png=sce_sys/icon0.png \
  -a $OUT/sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png \
  -a $OUT/sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png \
  -a $OUT/sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml \
  $OUT/pes5.vpk > /dev/null
ls -la $OUT/eboot.bin $OUT/pes5.vpk
