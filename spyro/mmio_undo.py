"""The translated code as the translator wrote it: takes out what mmio_calls.py put in.
usage: python3 -I spyro/mmio_undo.py <gen dir> <output dir>   (the Vita replaces the device libraries instead)"""
import re
import sys
from pathlib import Path

CALL = re.compile(r"\bMMIO_(R|S|W)(8|16|32)\(")


def close(s, i):
    depth = 0
    for j in range(i, len(s)):
        depth += (s[j] == "(") - (s[j] == ")")
        if not depth:
            return j
    raise ValueError(s)


def undo(s):
    out, i = "", 0
    while m := CALL.search(s, i):
        j = close(s, m.end() - 1)
        inside, sign = s[m.end():j], "S" if m[1] == "S" else ""
        out += s[i:m.start()]
        if m[1] == "W":
            depth, k = 0, 0
            while depth or inside[k] != ",":
                depth += (inside[k] == "(") - (inside[k] == ")")
                k += 1
            out += f"MEM{m[2]}({undo(inside[:k])}) = {undo(inside[k + 1:].strip())}"
        else:
            out += f"{sign}MEM{m[2]}({undo(inside)})"
        i = j + 1
    return out + s[i:]


src, dst = Path(sys.argv[1]), Path(sys.argv[2])
dst.mkdir(parents=True, exist_ok=True)
for p in sorted(src.iterdir()):
    text = p.read_text()
    if p.suffix == ".c" and "MMIO_" in text:
        text = "".join(undo(l) if "MMIO_" in l else l for l in text.splitlines(True))
    text = text.replace('#include "mmio_access.h"\n', "")
    # Instructions with nothing to do but order: postgen.py wants them as comments
    text = re.sub(r'RECOMP_UNIMPL\("(wbinvd|cli|sti)", \w+\); /\* TODO: \w+ \*/', r"(void)0; /* \1 */", text)
    # postgen.py reads a line up to its first comment: one inside a condition ("if ((_fa & 1u) /* fcompi */) goto ...") hid the
    # jump after it, and registers came out wrong (Spyro fell through the ground)
    if p.suffix == ".c":
        text = re.sub(r"^(?![ \t]*(?:/?\*|//)).*/\*.*$", lambda m: re.sub(r" ?/\*[^*]*\*/(?=.*[^\s].*)(?!\s*(?:/\*|$))", "", m[0]), text, flags=re.M)
    (dst / p.name).write_text(text)
