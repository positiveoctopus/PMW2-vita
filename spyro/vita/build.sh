#!/usr/bin/env bash
# The VPK: work/spyro/vita/build/spyroaht.vpk. Needs VITASDK, clang, and spyro/fetch.sh + spyro/translate.sh done.
# The VPK holds the game's translated code: for the owner of the copy only, never in the repository or a release.
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${VITASDK:?VITASDK non impostato}"
export PATH=$VITASDK/bin:$PATH
W=$PWD/work/spyro/v V=$PWD/work/spyro/vita
[ -d "$V/tree" ] || spyro/vita/setup.sh
mkdir -p "$W"
[ "$W/genp" -nt spyro/mmio_undo.py ] || { python3 -I spyro/mmio_undo.py work/spyro/gen "$W/genp"; rm -f "$W/genp/recomp_types.h"; touch "$W/genp"; }
# Again when the functions the host replaces change (about 2 minutes)
if [ ! -f "$W/gen-vita/.done" ] || [ -n "$(find spyro/vita/src "$V/tree/pgo/floats.txt" "$V/tree/tools" "$W/genp" -newer "$W/gen-vita/.done" -print -quit)" ]; then
  XBE=$PWD/game/spyro/default.xbe NATIVE=native python3 "$V/tree/tools/postgen.py" "$W/genp" "$W/gen-vita" | tail -1
  touch "$W/gen-vita/.done"
fi
# The bubble and the LiveArea from SteamGridDB (credits in livearea.py); without the network, our own drawing
ART=$V/livearea
python3 -I spyro/vita/livearea.py "$ART" "$ART/cache" && cp spyro/vita/art/template.xml "$ART/" || ART=$V/tree/art
# Shaders already compiled, if there are any (before cmake, which looks for the pack; work/spyro/vita/shaders: copies of ux0:data/shader_cache/SPYA00001)
[ ! -d "$V/shaders" ] || { python3 -I spyro/vita/shader_pack.py "$V/shaders" "$V/shaders.bin"; rm -f "$V/build/spyroaht.vpk"; }
cmake -S "$V/tree" -B "$V/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGEN_DIR="$W/gen-vita" -DVITAGL_LIB="$V/libvitaGL.a" -DGCOV=off \
  -DNATIVE=native -DHOST_OPT=-O3 -DLTO=ON -DPGO="$V/tree/pgo/spyro.profdata" -DSHADERS="$V/shaders.bin" -DART="$ART" > "$W/vita-cmake.log"
ninja -C "$V/build" > "$W/vita.log" 2>&1 || { grep -E 'error|undefined' "$W/vita.log"; exit 1; }
ls -l "$V/build/spyroaht.vpk"
