"""Host replacements for translated game functions.

Each function listed in runtime/pmw2/overrides.txt is implemented by the runtime (C code for the host, e.g.
runtime/pmw2/host_pmw2_ogg.c). In the split translated code its definition is renamed sub_X_guest, so every
call and the indirect-call table reach the host version. Idempotent; prints the parts it changed.

usage: apply_overrides.py overrides.txt work/c/split
"""
import os
import re
import sys

names = []
for ln in open(sys.argv[1], encoding="utf-8"):
    ln = ln.split("#")[0].strip()
    if ln:
        names.append("sub_%08X" % int(ln, 16))
d = sys.argv[2]
found = set()
for f in sorted(os.listdir(d)):
    if not f.endswith(".c"):
        continue
    p = os.path.join(d, f)
    txt = open(p, encoding="utf-8").read()
    new = txt
    for n in names:
        new, k = re.subn(r"^void %s\(void\)$" % n, "void %s_guest(void)" % n, new, flags=re.M)
        if k or re.search(r"^void %s_guest\(void\)$" % n, new, re.M):
            found.add(n)
    if new != txt:
        open(p, "w", encoding="utf-8").write(new)
        print("overrides: " + p)
missing = [n for n in names if n not in found]
if missing:
    raise SystemExit("overrides: no translated definition for " + " ".join(missing))
