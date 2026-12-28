#!/usr/bin/env bash
# Runs the Linux test build of the Vita's code without a window. usage: spyro/vita/pc/run.sh <seconds> [SPYRO_PAD script] [game folder]
# Prints its new folder under work/spyro/run: log, save/, and the picture of every ${EVERY:-60}th frame (fb*.ppm).
set -uo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p work/spyro/run; R=$(mktemp -d "$PWD/work/spyro/run/pc.XXXX"); mkdir "$R/save"
SPYRO_PAD="${2:-}" RECOMP_LANGUAGE=6 RECOMP_HEADLESS=1 RECOMP_PRESENT_DUMP="$R/fb" RECOMP_PRESENT_DUMP_EVERY="${EVERY:-60}" SDL_AUDIODRIVER=dummy \
  xvfb-run -a -s "-screen 0 1280x1024x24" timeout "$1" work/spyro/v/${BIN:-build-pc}/spyro-pc "${3:-game/spyro}" "$R/save" > "$R/log" 2>&1
echo "$R"
