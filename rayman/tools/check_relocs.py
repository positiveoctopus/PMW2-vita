#!/usr/bin/env python3
"""Does the game's code survive being loaded elsewhere? The PS Vita puts a program where it likes and corrects the
addresses in it from a list. This does the same with the .velf for a shift, and compares every byte with the same
program linked at the shifted place.   check_relocs.py <program.velf> <same program, linked at +shift> <shift>"""
import struct
import sys


def segments(d):
    off, = struct.unpack_from("<I", d, 28)
    n, = struct.unpack_from("<H", d, 44)
    return [struct.unpack_from("<8I", d, off + 32 * k) for k in range(n)]


def thumb16(d, o):  # movw/movt, Thumb
    a, b = struct.unpack_from("<HH", d, o)
    return (a & 15) << 12 | (a >> 10 & 1) << 11 | (b >> 12 & 7) << 8 | b & 255


def set_thumb16(d, o, v):
    a, b = struct.unpack_from("<HH", d, o)
    struct.pack_into("<HH", d, o, a & 0xFBF0 | v >> 12 & 15 | (v >> 11 & 1) << 10, b & 0x8F00 | (v >> 8 & 7) << 12 | v & 255)


velf, there = (bytearray(open(p, "rb").read()) for p in sys.argv[1:3])
shift = int(sys.argv[3], 0)
load = [s for s in segments(velf) if s[0] == 1]
base = [s[2] + shift for s in load]
count, unknown = {}, {}


def apply(code, seg, off, value):
    o = load[seg][1] + off
    at = base[seg] + off
    count[code] = count.get(code, 0) + 1
    if code in (2, 38):
        struct.pack_into("<I", velf, o, value & 0xFFFFFFFF)
    elif code == 47:
        set_thumb16(velf, o, value & 0xFFFF)
    elif code == 48:
        set_thumb16(velf, o, value >> 16 & 0xFFFF)
    elif code in (43, 44):
        v = value & 0xFFFF if code == 43 else value >> 16 & 0xFFFF
        w, = struct.unpack_from("<I", velf, o)
        struct.pack_into("<I", velf, o, w & 0xFFF0F000 | (v >> 12) << 16 | v & 0xFFF)
    elif code in (0, 40):
        pass
    elif code in (3, 10, 28, 29, 30, 42):
        pass  # relative: both segments move together here
    else:
        unknown[code] = unknown.get(code, 0) + 1


for s in segments(velf):
    if s[0] != 0x60000000:
        continue
    o, end = s[1], s[1] + s[4]
    while o < end:
        w, x = struct.unpack_from("<II", velf, o)
        sym, code, dat = w >> 4 & 15, w >> 8 & 255, w >> 16 & 15
        symbase = base[sym] if sym != 15 else 0
        if w & 15 == 0:
            off, = struct.unpack_from("<I", velf, o + 8)
            apply(code, dat, off, symbase + x)
            if w >> 28:
                apply(w >> 20 & 255, dat, off + (w >> 28) * 2, symbase + x)
            o += 12
        elif w & 15 == 1:
            apply(code, dat, (w >> 20) | (x & 0x3FF) << 12, symbase + (x >> 10))
            o += 8
        else:
            sys.exit(f"relocation format {w & 15}")
if unknown:
    sys.exit(f"unknown relocations {unknown}")
other = [s for s in segments(there) if s[0] == 1]
bad = 0
for k, (a, b) in enumerate(zip(load, other)):
    n = min(a[4], b[4])
    assert b[2] == a[2] + shift, (hex(a[2]), hex(b[2]))
    x, y = velf[a[1]:a[1] + n], there[b[1]:b[1] + n]
    diff = [i for i in range(0, n - 3, 2) if x[i:i + 2] != y[i:i + 2]]
    bad += len(diff)
    print(f"segment {k}: {n} bytes, {len(diff)} halfwords differ", [hex(a[2] + i) for i in diff[:6]])
print("relocations by type", dict(sorted(count.items())))
sys.exit(bad != 0)
