#!/usr/bin/env bash
# Makes work/spyro/vita: the Vita runtime of FIFA Street 2 (GPL-3.0) with Spyro's own files over it, and its vitaGL.
#   spyro/vita/setup.sh         
# Edit spyro/vita/ (files, vita.patch), not work/spyro/vita: this script writes it anew.
set -euo pipefail
cd "$(dirname "$0")/../.."
V=$PWD/work/spyro/vita S=$PWD/spyro/vita
mkdir -p "$V"
get() { # folder url full-commit
  if [ ! -d "$V/$1/.git" ]; then git init -q "$V/$1"; git -C "$V/$1" remote add origin "$2"; fi
  git -C "$V/$1" cat-file -e "$3^{commit}" 2>/dev/null || git -C "$V/$1" fetch -q --depth 1 origin "$3"
  git -C "$V/$1" -c advice.detachedHead=false checkout -q -f "$3"
}
get ref https://github.com/vitarchy/fifa-street-2-xbox-vita 6ca08de98ba347baebc1417858a2232350b44276
N=$(mktemp -d "$V/tree.XXXXXX")
cp -r "$V/ref/vita/." "$N"
# Names first, so that the patch is made of real changes only
grep -rlE 'fifastreet2|FIFS00002' "$N" | xargs sed -i 's/ux0:data\/fifastreet2/ux0:data\/spyroaht/g; s/FIFS00002/SPYA00001/g; s/fifastreet2/spyroaht/g'
# The game's own hand-written functions are of the other game
rm -f "$N"/src/{native,d3d,logic,input,sound,system}.c
rm -rf "$N/pgo"
touch "$N"/src/{native,d3d,logic}.c   # postgen.py reads them
[ ! -s "$S/vita.patch" ] || patch -s -p1 -d "$N" < "$S/vita.patch"
cp "$S"/src/* "$N/src/"
cp -r "$S/art" "$N/art"
[ ! -d "$S/pgo" ] || cp -r "$S/pgo" "$N/pgo"
# Only what changed is touched, so that a rebuild stays short
mkdir -p "$V/tree"
rsync -rc --delete --exclude /inc/vgl "$N/" "$V/tree/"
rm -rf "$N"
if [ ! -f "$V/libvitaGL.a" ] || [ "${VITAGL:-0}" = 1 ]; then
  get vgl https://github.com/Rinnegatamante/vitaGL "$(cat "$V/ref/vitagl/BASE")"
  git -C "$V/vgl" apply "$V/ref/vitagl/vitagl-fifastreet2.patch"
  make -C "$V/vgl" -j"$(nproc)" NO_SPLASHSCREEN=1 LOG_ERRORS=1 HAVE_SHARK_LOG=1 HAVE_VERTEX_LAYOUT_CACHE=1 \
    HAVE_SHADER_CACHE=1 STORE_DEPTH_STENCIL=1 USE_SCRATCH_MEMORY=1 > "$V/vgl.log" 2>&1
  cp "$V/vgl/libvitaGL.a" "$V/vgl/source/vitaGL.h" "$V/"
fi
mkdir -p "$V/tree/inc/vgl"; cmp -s "$V/vitaGL.h" "$V/tree/inc/vgl/vitaGL.h" || cp "$V/vitaGL.h" "$V/tree/inc/vgl/"
echo "work/spyro/vita/tree pronto"
