#!/usr/bin/env bash
# Writes spyro/vita/vita.patch from the changes made in work/spyro/vita/tree (files of spyro/vita/src excluded: copy those by hand).
set -euo pipefail
cd "$(dirname "$0")/../.."
S=$PWD/spyro/vita T=$PWD/work/spyro/vita
P=$(mktemp); cp "$S/vita.patch" "$P"; : > "$S/vita.patch"
rm -rf "$T/base"; mv "$T/tree" "$T/tree.mine"
"$S/setup.sh" > /dev/null; mv "$T/tree" "$T/base"; mv "$T/tree.mine" "$T/tree"
X=(); for f in "$S"/src/*; do X+=(-x "$(basename "$f")"); done
(cd "$T" && diff -ruN -x vgl -x pgo "${X[@]}" base tree) > "$S/vita.patch" || [ $? = 1 ]
echo "$(grep -c '^+++' "$S/vita.patch") file; prima: $(grep -c '^+++' "$P" || true)"
