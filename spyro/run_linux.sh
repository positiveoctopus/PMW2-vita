#!/usr/bin/env bash
# Runs the translated game on Linux. usage: spyro/run_linux.sh [seconds] [program] [game folder]
# Everything goes to work/spyro/run: out (the game's own messages), log (the runtime's), data (saves, partitions).
set -uo pipefail
cd "$(dirname "$0")/.."
R=$PWD/work/spyro/run; mkdir -p "$R/data"
XDG_DATA_HOME=$R/data timeout "${1:-20}" "${2:-work/spyro/l32/game}" "${3:-game/spyro}" > "$R/out" 2> "$R/log"
echo "codice $? (124: tempo scaduto)"
grep -v 'KERNEL\] #\|returned 0x\|GS 0\|KERNEL\]   ord\|summary' "$R/log" | tail -"${LINES_SHOWN:-30}" | cut -c1-190
