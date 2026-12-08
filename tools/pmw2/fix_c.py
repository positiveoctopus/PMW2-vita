"""Post-process xboxrecomp's recompiled.c for PMW2.

Calls to addresses that are not a known function (9 of them, in bytes that StarForce left as junk after
patch.dll's hooks, so never reached) become rc_bad_target(va): the runtime logs the address and stops, instead
of the build failing on an undeclared symbol.

usage: fix_c.py recompiled.c
"""
import re
import sys

p = sys.argv[1]
txt = open(p, encoding="utf-8").read()
dec = set(re.findall(r"^void (sub_[0-9A-F]{8})\(void\);", txt, re.M))
bad = set()


def fix(m):
    name = m.group(2)
    if name in dec:
        return m.group(0)
    bad.add(name)
    return f"rc_bad_target({m.group(1)})"


txt = re.sub(r"RECOMP_ABI_CALL\((0x[0-9A-F]+u), (sub_[0-9A-F]{8})\)", fix, txt)
txt = re.sub(r"\b(sub_[0-9A-F]{8})\(\)", lambda m: m.group(0) if m.group(1) in dec or bad.add(m.group(1)) else f"rc_bad_target(0x{m.group(1)[4:]}u)", txt)
left = {n for n in re.findall(r"\b(sub_[0-9A-F]{8})\b", txt) if n not in dec}
if left:
    raise SystemExit(f"undeclared references left: {sorted(left)}")
if "void rc_bad_target(" not in txt:
    txt = txt.replace('#include <math.h>\n', '#include <math.h>\nvoid rc_bad_target(unsigned va);\n', 1)
open(p, "w", encoding="utf-8").write(txt)
print(f"{len(bad)} unknown call targets -> rc_bad_target: {sorted(bad)}")
