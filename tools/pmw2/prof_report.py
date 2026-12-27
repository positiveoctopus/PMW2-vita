#!/usr/bin/env python3
"""Tables from a PMW2_PROF capture of the Linux build: self and inclusive time per function.

usage: prof_report.py <capture>[,<capture>...] [binary] [rows]"""
import bisect
import collections
import re
import subprocess
import sys

cap = sys.argv[1]
exe = sys.argv[2] if len(sys.argv) > 2 else "work/linux/pmw2_linux"
rows = int(sys.argv[3]) if len(sys.argv) > 3 else 40
syms = []
for ln in subprocess.run(["nm", "-n", exe], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) == 3 and p[1] in "tTwW" and not p[2].startswith(".L"):
        syms.append((int(p[0], 16), p[2]))
host = [a for a, _ in syms]
guest = sorted({int(m[1], 16) for _, n in syms if (m := re.match(r"sub_([0-9A-F]{8})(_guest)?$", n))})
lines, frames, ms = [], 0, 0.0
for c in cap.split(","):
    head, *more = open(c)
    lines += more
    frames += int(head.split()[2])
    ms += float(head.split()[4])
self_, incl = collections.Counter(), collections.Counter()
total = 0
for ln in lines:
    v = [int(x, 16) for x in ln.split()]
    i = bisect.bisect_right(host, v[0]) - 1
    name = syms[i][1] if 0 <= i and v[0] < host[-1] + 0x10000 else "libs/kernel"
    m = re.match(r"sub_([0-9A-F]{8})$", name)
    self_[name] += 1
    total += 1
    seen = {name}
    for r in v[1:]:
        seen.add("sub_%08X" % guest[bisect.bisect_right(guest, r) - 1])
    for s in seen:
        incl[s] += 1
k = ms / frames / max(total, 1)
print("%d frames, %.2f ms CPU per frame, %d samples" % (frames, ms / frames, total))
print("%-34s %6s %7s | %-14s %6s %7s" % ("self", "%", "ms/f", "inclusive", "%", "ms/f"))
for (a, n), (b, m) in zip(self_.most_common(rows), incl.most_common(rows)):
    print("%-34s %6.2f %7.3f | %-14s %6.2f %7.3f" % (a[:34], 100 * n / total, n * k, b[:14], 100 * m / total, m * k))
