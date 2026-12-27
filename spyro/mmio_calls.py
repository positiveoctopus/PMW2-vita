"""Turns device register accesses in translated code into calls (xbox_MmioRead / xbox_MmioWrite).

usage: python3 -I spyro/mmio_calls.py <gen dir> [function address | first-last ...]   (hexadecimal)

A 32-bit host has no room to trap them as page faults. In every function that names an address in
0xFE800000..0xFEFFFFFF (APU, AC97, USB), and in those listed, each access that is not to the stack checks its address
(MMIO_R*/MMIO_W* in host/mmio_access.h). A function that only gets such a pointer as an argument has to be listed.
Rerunning changes nothing.
"""
import re
import sys
from pathlib import Path

LO, HI = 0xFE800000, 0xFF000000
FUNC = re.compile(r"^void (sub_([0-9A-F]{8})|xbe_entry_point)\(void\)\s*$")
NUM = re.compile(r"(?<![\w.])-?\s*(?:0x[0-9A-Fa-f]+|\d+)(?=u?\b)")
MEM = re.compile(r"(?<!\w)(S?MEM(?:8|16|32))\(")


def device(line):
    return any(LO <= int(n.replace(" ", ""), 0) & 0xFFFFFFFF < HI for n in NUM.findall(line.split("/*")[0])
               if n.replace(" ", "")[:1] == "-" or int(n, 0) > 0xFFFF)


def close(s, i):
    depth = 0
    for j in range(i, len(s)):
        depth += (s[j] == "(") - (s[j] == ")")
        if not depth:
            return j
    raise ValueError(s)


def rewrite(s):
    out, i = "", 0
    while m := MEM.search(s, i):
        j = close(s, m.end() - 1)
        addr, name = s[m.end():j], m[1]
        if re.match(r"(esp|ebp)\b", addr):
            out, i = out + s[i:j + 1], j + 1
            continue
        store = re.match(r"\s*=(?!=)\s*", s[j + 1:])
        out += s[i:m.start()]
        if store:
            end = s.index(";", j)
            out += f"MMIO_W{name[3:]}({addr}, {rewrite(s[j + 1 + store.end():end])})"
            i = end
        else:
            out += f"MMIO_{'S' if name[0] == 'S' else 'R'}{name.lstrip('S')[3:]}({rewrite(addr)})"
            i = j + 1
    return out + s[i:]


def main():
    gen, listed = Path(sys.argv[1]), [[int(x, 16) for x in (a.split('-') * 2)[:2]] for a in sys.argv[2:]]
    changed = 0
    for path in sorted(gen.glob("recomp_[0-9]*.c")):
        lines = path.read_text().split("\n")
        starts = [i for i, l in enumerate(lines) if FUNC.match(l)] + [len(lines)]
        for a, b in zip(starts, starts[1:]):
            m = FUNC.match(lines[a])
            if not (m[2] and any(a0 <= int(m[2], 16) <= a1 for a0, a1 in listed)) and not any(map(device, lines[a:b])):
                continue
            changed += 1
            lines[a:b] = [rewrite(l) for l in lines[a:b]]
        text = "\n".join(lines)
        if '"mmio_access.h"' not in text:
            text = text.replace('#include "recomp_funcs.h"', '#include "recomp_funcs.h"\n#include "mmio_access.h"', 1)
            assert '"mmio_access.h"' in text, path
        if text != path.read_text():
            path.write_text(text)
    print(f"{changed} funzioni con registri")


main()
