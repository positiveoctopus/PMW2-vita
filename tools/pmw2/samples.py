#!/usr/bin/env python3
"""samples.bin of the console -> the format of prof_report.py and prof_tree.py. usage: samples.py <samples.bin> <out> [first picture] [last]"""
import struct, sys
d = open(sys.argv[1], "rb").read(); w = struct.unpack("<%dI" % (len(d) // 4), d)
lo, hi = int(sys.argv[3]) if len(sys.argv) > 3 else 0, int(sys.argv[4]) if len(sys.argv) > 4 else 1 << 30
i, rows, frames = 0, [], set()
while i < len(w):
    n, f = w[i] & 255, w[i] >> 8
    if lo <= f <= hi: rows.append("0 " + " ".join("%x" % v for v in w[i + 1:i + 1 + n])); frames.add(f)
    i += 1 + n
open(sys.argv[2], "w").write("# frames %d cpu_ms %.3f\n" % (max(frames) - min(frames) + 1, len(rows) * 10.0) + "\n".join(rows) + "\n")
print(len(rows), "samples")
