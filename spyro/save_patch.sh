#!/usr/bin/env bash
# Writes the edits made in work/spyro/<upstream> back to spyro/patches/.
set -euo pipefail
cd "$(dirname "$0")/.."
for n in xboxrecomp spyro-aht-pc; do
  git -C work/spyro/$n add -N . 2>/dev/null || true
  git -C work/spyro/$n diff HEAD > spyro/patches/$n.patch
  [ -s spyro/patches/$n.patch ] || rm spyro/patches/$n.patch
done
ls -l spyro/patches
