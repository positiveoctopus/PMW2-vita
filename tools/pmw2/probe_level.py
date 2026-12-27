#!/usr/bin/env python3
"""Make a local Linux probe image whose first level (Forest 1) is another level of the game.

usage: probe_level.py PMW2_flat.exe output.exe forest2     (trees1..4, snow1..4, lava1..4, ocean1..4, ghost1..4, ...)
"""

import argparse
import struct
from pathlib import Path


VA_FILE_DELTA = 0x400C00  # Flattened .sforce mapping for the supported PMW2 image.
FOREST_ONE = 0x66DE68     # Level table entries are 28 bytes: title, name, five more words.
ENTRY = 28


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("guest", type=Path, help="existing local PMW2_flat.exe")
    parser.add_argument("output", type=Path, help="separate scratch image for Linux")
    parser.add_argument("level", help="internal level name")
    args = parser.parse_args()
    if args.guest.resolve() == args.output.resolve():
        parser.error("output must be different from the original guest image")

    image = bytearray(args.guest.read_bytes())

    def level_name(entry):
        start = struct.unpack_from("<I", image, entry + 4)[0] - VA_FILE_DELTA
        return image[start:image.index(b"\0", start)].decode("latin-1") if 0 < start < len(image) else ""

    first = FOREST_ONE - VA_FILE_DELTA
    if image[:2] != b"MZ" or len(image) < first + 40 * ENTRY or level_name(first) != "forest1":
        parser.error("unexpected level table")
    for entry in range(first - 8 * ENTRY, first + 24 * ENTRY, ENTRY):
        if level_name(entry) == args.level:
            break
    else:
        parser.error("no level named " + args.level)
    image[first:first + 8] = image[entry:entry + 8]
    args.output.write_bytes(image)


if __name__ == "__main__":
    main()
