#!/usr/bin/env python3
"""Call tree of a PMW2_PROF capture. usage: prof_tree.py <capture>[,..] <binary> [least percent] [root]"""
import bisect, collections, re, subprocess, sys
syms = []
for ln in subprocess.run(["nm", "-n", sys.argv[2]], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) == 3 and p[1] in "tTwW" and not p[2].startswith(".L"): syms.append((int(p[0], 16), p[2]))
host = [a for a, _ in syms]
guest = sorted({int(m[1], 16) for _, n in syms if (m := re.match(r"sub_([0-9A-F]{8})(_guest)?$", n))})
least = float(sys.argv[3]) if len(sys.argv) > 3 else 2
root = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0
tree, total = collections.Counter(), 0
for c in sys.argv[1].split(","):
    for ln in list(open(c))[1:]:
        v = [int(x, 16) for x in ln.split()]
        i = bisect.bisect_right(host, v[0]) - 1
        leaf = syms[i][1] if 0 <= i and v[0] < host[-1] + 0x10000 else "libs"
        path = ["%06X" % guest[bisect.bisect_right(guest, r) - 1] for r in reversed(v[1:])]
        leaf = re.sub(r"sub_00(\w{6}).*", r"\1", leaf)
        if not path or path[-1] != leaf: path.append(leaf)
        total += 1
        if root:
            r = "%06X" % root
            if r not in path: continue
            path = path[path.index(r):]
        for k in range(1, len(path) + 1): tree[tuple(path[:k])] += 1
def show(p, d):
    kids = sorted(((n, q) for q, n in tree.items() if len(q) == len(p) + 1 and q[:len(p)] == p), reverse=True)
    for n, q in kids:
        if 100 * n / total >= least: print("%5.1f%% %s%s" % (100 * n / total, "  " * d, q[-1])); show(q, d + 1)
show((), 0)
