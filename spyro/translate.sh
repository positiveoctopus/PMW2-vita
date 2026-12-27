#!/usr/bin/env bash
# default.xbe (USA or Europe) -> C in work/spyro/gen (game code: never commit it).
#   spyro/translate.sh [game/spyro/default.xbe]
set -euo pipefail
cd "$(dirname "$0")/.."
XBE=$(realpath "${1:-game/spyro/default.xbe}"); GEN=$PWD/work/spyro/gen; PORT=$PWD/work/spyro/spyro-aht-pc
case $(sha1sum "$XBE" | cut -d' ' -f1) in
  6497fe791466e1f3ec144f48ff2d026c2ce552df) SEEDS=$PORT/tools/seeds_eu.json; echo "edizione europea" ;;
  4f1658aac4a644b7b3db3abf31663f38882e9520) SEEDS=$PORT/tools/seeds.json; echo "edizione USA" ;;
  *) echo "default.xbe sconosciuto"; exit 1 ;;
esac
cd work/spyro/xboxrecomp
A=$PWD/../analysis.json
python3 -m tools.xbe_parser "$XBE" --json "$A" > ../parser.log
python3 -m tools.disasm "$XBE" --analysis-json "$A" --seed-functions "$SEEDS" --force > ../disasm.log 2>&1
python3 -m tools.func_id "$XBE" > ../func_id.log 2>&1
python3 -m tools.abi_analysis "$XBE" > ../abi.log 2>&1
rm -rf "$GEN"; mkdir -p "$GEN"
python3 -m tools.recomp "$XBE" --all --split 250 --gen-dir "$GEN" > ../recomp.log 2>&1
tail -6 ../recomp.log
