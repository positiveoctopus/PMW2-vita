#!/usr/bin/env bash
# Upstream sources of the Spyro port, at fixed commits, into work/spyro/ (never committed).
#   spyro/fetch.sh            # clone, or put the clones back at the pinned commits, then apply spyro/patches/
#   SRC=/path spyro/fetch.sh  # clone from local copies in /path instead of GitHub
set -euo pipefail
cd "$(dirname "$0")/.."
W=work/spyro
mkdir -p $W
get() {  # name branch commit
  local from="${SRC:-https://github.com/Starkka15}/$1" to="$W/$1"
  [ -d "$to/.git" ] || git clone -q -b "$2" "$from" "$to"
  git -C "$to" cat-file -e "$3^{commit}" 2>/dev/null || git -C "$to" fetch -q origin "$2"
  if [ -n "$(git -C "$to" status --porcelain --untracked-files=no)" ] &&
     ! git -C "$to" diff "$3" | cmp -s - "$PWD/spyro/patches/$1.patch"; then
    echo "$to has changes that are not in spyro/patches/$1.patch: save them first (spyro/save_patch.sh)"; exit 1
  fi
  git -C "$to" checkout -q -f "$3"
  [ ! -s "spyro/patches/$1.patch" ] || git -C "$to" apply "$PWD/spyro/patches/$1.patch"
  echo "$1 @ ${3:0:8}"
}
get xboxrecomp   spyro-aht-1.0.0 ba8346d59e73c4bad63a0299eafc7d59b7f1a123
get spyro-aht-pc "main"          364ae29dc4cf0f14472fb244f69fc935ae92a7e5
