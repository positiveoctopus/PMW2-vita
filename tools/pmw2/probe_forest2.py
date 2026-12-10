#!/usr/bin/env python3
"""Make a local Linux probe image that starts Forest 2 from the Forest 1 slot."""

import argparse
import struct
from pathlib import Path


VA_FILE_DELTA = 0x400C00  # Flattened .sforce mapping for the supported PMW2 image.
FOREST_ONE = 0x66DE68
FOREST_TWO = 0x66DE84


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("guest", type=Path, help="existing local PMW2_flat.exe")
    parser.add_argument("output", type=Path, help="separate scratch image for Linux")
    args = parser.parse_args()
    if args.guest.resolve() == args.output.resolve():
        parser.error("output must be different from the original guest image")

    image = bytearray(args.guest.read_bytes())
    first = FOREST_ONE - VA_FILE_DELTA
    second = FOREST_TWO - VA_FILE_DELTA
    if len(image) < second + 28 or image[:2] != b"MZ":
        parser.error("expected a flattened PMW2 image")
    if (struct.unpack_from("<2I", image, first) != (0x66F2B0, 0x66F2A8)
            or struct.unpack_from("<2I", image, second) != (0x66F29C, 0x66F294)
            or image[first + 8:first + 28] != image[second + 8:second + 28]):
        parser.error("unexpected level table")
    image[first:first + 8] = image[second:second + 8]
    args.output.write_bytes(image)


if __name__ == "__main__":
    main()
