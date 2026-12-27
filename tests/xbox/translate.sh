#!/usr/bin/env bash
# Our test XBE -> C in work/xbox_demo/gen. Uses its own copy of the tools: they keep their results inside their folder.
set -euo pipefail
cd "$(dirname "$0")/../.."
P=$PWD; X=$P/work/xbox_demo/game/default.xbe; T=$P/work/xbox_demo/tools
rm -rf "$T" work/xbox_demo/gen; mkdir -p "$T" work/xbox_demo/gen
cp -r work/spyro/xboxrecomp/{tools,templates} "$T/"
rm -rf "$T"/tools/*/output
cd "$T"
A=$P/work/xbox_demo/game/default_analysis.json
python3 -m tools.xbe_parser "$X" --json "$A" > /dev/null
python3 -m tools.disasm "$X" --force > log 2>&1
python3 -m tools.func_id "$X" >> log 2>&1
python3 -m tools.abi_analysis "$X" >> log 2>&1
python3 -m tools.recomp "$X" --all --split 250 --gen-dir "$P/work/xbox_demo/gen" >> log 2>&1
grep 'functions (' log
