#!/usr/bin/env bash
# Spyro (Europe) for Linux from work/spyro/gen. The two ranges are the libraries that drive the devices: DSOUND and XPP
# (USB, pads); they pass register pointers around.
cd "$(dirname "$0")/.."
MMIO_FUNCTIONS="2B5BA0-2BFAD4 2E78C0-2EF01C" exec spyro/build_linux.sh work/spyro/gen work/spyro/l${1:-32} ${1:-32}
