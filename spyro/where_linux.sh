#!/usr/bin/env bash
# Where the game's main thread is after some seconds: spyro/where_linux.sh [seconds] [game folder]
cd "$(dirname "$0")/.."
R=$PWD/work/spyro/run; mkdir -p "$R/data"
XDG_DATA_HOME=$R/data work/spyro/l32/game "${2:-game/spyro}" > "$R/out" 2> "$R/log" &
P=$!; sleep "${1:-5}"
for _ in 1 2; do
  timeout 60 gdb -p $P -batch -ex 'thread 1' -ex 'bt 18' 2>/dev/null | grep -o '^#.*' | cut -c1-140; echo --; sleep 1
done
kill $P
