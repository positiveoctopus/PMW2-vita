#!/usr/bin/env bash
# The Linux test build of the Vita's code (spyro/vita/setup.sh and spyro/translate.sh first): work/spyro/v/build-pc/spyro-pc
set -euo pipefail
cd "$(dirname "$0")/../../.."
W=$PWD/work/spyro/v V=$PWD/work/spyro/vita
mkdir -p "$W"
if [ ! -d "$W/xr/.git" ]; then
  git init -q "$W/xr"; git -C "$W/xr" remote add origin https://github.com/sp00nznet/xboxrecomp
  git -C "$W/xr" fetch -q --depth 1 origin e71693bb389e604cefd2f39dc35cc18b1a8ff5c2
  git -C "$W/xr" -c advice.detachedHead=false checkout -q FETCH_HEAD
  git -C "$W/xr" apply "$V/ref/patches/xboxrecomp.patch"
fi
# The console's language, as on the Vita (src/system.c)
sed -i '/case XC_LANGUAGE:/,/break;/s/^\( *\)\*(PULONG)Value = .*/\1{ extern int xbox_language(void); *(PULONG)Value = (ULONG)xbox_language(); }/' "$W/xr/src/kernel/kernel_xbox.c"
grep -q 'xbox_language' "$W/xr/src/kernel/kernel_xbox.c"
# The game's own 16:9, as on the Vita (xbox_widescreen in src/system.c): the set says so in its flags and in the cable's word
python3 -I - "$W/xr/src/kernel" <<'E'
import sys
def put(name, old, new):
    p = f'{sys.argv[1]}/{name}'; t = open(p).read()
    if new in t: return
    assert t.count(old) == 1, name
    open(p, 'w').write(t.replace(old, new))
put('kernel_xbox.c', '    if (widescreen && strcmp(widescreen, "1") == 0)', '    extern int xbox_widescreen(void);\n    (void)widescreen;\n    if (xbox_widescreen())')
put('kernel_hal.c', '                | AV_REFRESH_60Hz;\n        break;', '                | AV_REFRESH_60Hz;\n        { extern int xbox_widescreen(void); if (xbox_widescreen()) *Result |= 0x00010000u; }\n        break;')
put('kernel_bridge.c', '        uint32_t got = (uint32_t)ios.Information;\n', '        uint32_t got = (uint32_t)ios.Information;\n        { extern void spyro_file_read(uint8_t *data, uint32_t n); if (got) spyro_file_read((uint8_t *)XBOX_TO_NATIVE(buffer_va), got); }\n')
E
[ "$W/genp" -nt spyro/mmio_undo.py ] || { python3 -I spyro/mmio_undo.py work/spyro/gen "$W/genp"; rm -f "$W/genp/recomp_types.h"; touch "$W/genp"; }
# Again when the functions the host replaces change
if [ ! -f "$W/gen-pc/.done" ] || [ -n "$(find spyro/vita/src spyro/vita/pc/gen_pc.py "$V/tree/tools" "$W/genp" -newer "$W/gen-pc/.done" -print -quit)" ]; then
  XBE=$PWD/game/spyro/default.xbe python3 spyro/vita/pc/gen_pc.py "$V/tree/tools" "$W/genp" "$W/gen-pc" | tail -1
  touch "$W/gen-pc/.done"
fi
if [ ! -d "$W/gpu" ] || [ spyro/vita/pc/gpu.patch -nt "$W/gpu" ]; then
  rm -rf "$W/gpu"; cp -r "$V/ref/pc/gpu" "$W/gpu"; patch -s -p2 -d "$W/gpu" < spyro/vita/pc/gpu.patch; touch "$W/gpu"
fi
cmake -S spyro/vita/pc -B "$W/build-pc" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DREF="$V/ref" \
  -DGPU_DIR="$W/gpu" -DVITA="$V/tree" -DGENERATED_DIR="$W/gen-pc" -DXBOXRECOMP_DIR="$W/xr" > "$W/pc-cmake.log"
nice ninja -C "$W/build-pc" spyro-pc > "$W/pc.log" 2>&1 || { grep -E 'error:|undefined|multiple' "$W/pc.log"; exit 1; }
echo "$W/build-pc/spyro-pc"
