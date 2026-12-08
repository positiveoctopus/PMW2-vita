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

# A function that runs off its end (its last instruction is not ret/jmp: the disassembler cut it where another
# function starts, e.g. a seeded switch case) must continue into the next one, like the x86 code does.
ranges = dict(re.findall(r"^ \* (sub_[0-9A-F]{8})\n \* Original: 0x[0-9A-F]+ - 0x([0-9A-F]+)", txt, re.M))
out, fall, noseed = [], 0, set()
cur = None
lines = txt.split("\n")
i = 0
for ln in lines:
    m = re.match(r"^void (sub_[0-9A-F]{8})\(void\)$", ln)
    if m:
        cur = m.group(1)
    if cur and ln == "}":
        # last code line of the body
        j = len(out) - 1
        while j > 0 and (not out[j].strip() or out[j].strip().startswith("#undef") or out[j].strip().startswith("#define")
                         or re.match(r"^loc_[0-9A-F]+: ;$", out[j].strip())):
            j -= 1
        last = out[j].strip()
        nxt = "sub_" + ranges.get(cur, "").zfill(8)
        if (not re.search(r"\breturn;|\bgoto loc_[0-9A-F]+;\s*(/\*.*\*/)?$", last) or "if (" in last) and nxt in dec:
            out.insert(j + 1, f"    g_seh_ebp = ebp; {nxt}(); return; /* falls through into the next function */")
            fall += 1
        elif not re.search(r"\breturn;|\bgoto loc_[0-9A-F]+;\s*(/\*.*\*/)?$", last) or "if (" in last:
            noseed.add(int(ranges.get(cur, "0"), 16))
        cur = None
    out.append(ln)
txt = "\n".join(out)
print(f"{fall} functions fall through into the next one")
if noseed:
    print("ends with no function after them (add as seeds): " + " ".join(f"0x{a:08X}" for a in sorted(noseed)))
left = {n for n in re.findall(r"\b(sub_[0-9A-F]{8})\b", txt) if n not in dec}
if left:
    raise SystemExit(f"undeclared references left: {sorted(left)}")
if "void rc_bad_target(" not in txt:
    txt = txt.replace('#include <math.h>\n', '#include <math.h>\nvoid rc_bad_target(unsigned va);\n', 1)
open(p, "w", encoding="utf-8").write(txt)
print(f"{len(bad)} unknown call targets -> rc_bad_target: {sorted(bad)}")
