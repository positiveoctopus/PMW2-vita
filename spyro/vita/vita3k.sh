#!/usr/bin/env bash
# Runs the VPK in Vita3K on Linux without a window and takes a picture of the screen every few seconds.
#   spyro/vita/vita3k.sh <seconds> [SPYRO_PAD script]        EV=<seconds between pictures, 5>  LIBSHACCCG=<your libshacccg.suprx, first time>
#   SPYRO_LANG= : the console's language
# Everything is in work/spyro/v3k: boot.log, vita3k.log, foto.png. What it tells is whether the program works, never how fast it
# is on a console: Vita3K does not keep the Vita's times. Needs xvfb, x11-apps, imagemagick, mesa-vulkan-drivers (amd64).
set -uo pipefail
cd "$(dirname "$0")/../.."
D=$PWD/work/spyro/v3k H=$PWD/work/spyro/v3k/home; mkdir -p "$H"
if [ ! -d "$D/squashfs-root" ]; then
  curl -fsSL -o "$D/v3k.AppImage" https://github.com/Vita3K/Vita3K/releases/download/continuous/Vita3K-x86_64.AppImage || exit 1
  (cd "$D" && chmod +x v3k.AppImage && ./v3k.AppImage --appimage-extract > /dev/null)
fi
F=$H/share/Vita3K/Vita3K G=$H/share/Vita3K/Vita3K/ux0/data/spyroaht
mkdir -p "$G" "$F/ur0/data" "$F/ux0/app/SPYA00001"
[ -z "${LIBSHACCCG:-}" ] || install -m 644 "$LIBSHACCCG" "$F/ur0/data/libshacccg.suprx"
[ -f "$F/ur0/data/libshacccg.suprx" ] || { echo "manca libshacccg.suprx: LIBSHACCCG=<file>"; exit 1; }
(cd "$F/ux0/app/SPYA00001" && unzip -qo "$OLDPWD/work/spyro/vita/build/spyroaht.vpk")
cp -rs "$PWD/game/spyro/." "$G/" 2>/dev/null
# Linux folders mind the case of the names, the Vita's do not
{ echo RECOMP_FIX_CASE=1; [ -z "${SPYRO_LANG-6}" ] || echo "SPYRO_LANG=${SPYRO_LANG-6}"; echo "SPYRO_PAD=${2:-}"; [ -z "${ENV:-}" ] || printf '%b\n' "$ENV"; } > "$G/env.txt"
sed 's|"libvulkan_lvp|"/usr/lib/x86_64-linux-gnu/libvulkan_lvp|' /usr/share/vulkan/icd.d/lvp_icd.json > "$D/lvp.json"
S=$(mktemp -d "$D/foto.XXXX"); rm -f "$G/boot.log"
export HOME=$H XDG_DATA_HOME=$H/share XDG_CONFIG_HOME=$H/cfg XDG_CACHE_HOME=$H/cache XDG_RUNTIME_DIR=$H SDL_AUDIODRIVER=dummy
export VK_DRIVER_FILES=$D/lvp.json S EV="${EV:-5}"
(cd "$D" && xvfb-run -a -s "-screen 0 1280x720x24" timeout -k 5 "$1" bash -c '
  squashfs-root/AppRun --frontend sdl -B Vulkan -r SPYA00001 & P=$!; trap "kill $P" TERM; i=0
  while sleep "$EV"; do kill -0 $P 2>/dev/null || break; i=$((i + 1)); xwd -root -silent -out "$S/$(printf %03d $i).xwd"; done') > "$D/vita3k.log" 2>&1
cp "$G/boot.log" "$D/boot.log"
for f in "$S"/*.xwd; do convert "$f" -resize 426x240 "${f%.xwd}.png" && rm "$f"; done
montage "$S"/*.png -tile 4x -geometry +2+2 "$D/foto.png"; echo "$D/foto.png"
grep -a 'FATAL\|HANG\] no\|\[EXIT\]' "$D/boot.log" | tail -3
