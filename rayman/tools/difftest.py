#!/usr/bin/env python3
"""Compares each function of the game as compiled for ARM (guest32 pass) with a reference: the same C for the PS2's
CPU family, with plain pointers and the PS2's addresses. Both run under qemu, from the same made-up memory; the return
value, every changed word of the game's memory and every call that leaves the game's code must be the same.

  arm_build.py ... --target linux --out <work>/arm ; arm_build.py ... --target mips --out <work>/mips
  difftest.py --work <work> [--seeds 4]       or, for one function: difftest.py --work <work> --show <name> <seed>

The game's data is not needed. What this cannot tell: speed, and anything of the PS Vita's system.
"""
from __future__ import annotations

import argparse
import collections
import concurrent.futures as cf
import os
import re
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
ap = argparse.ArgumentParser()
ap.add_argument("--work", type=Path, required=True)
ap.add_argument("--seeds", type=int, default=4)
ap.add_argument("--first", type=int, default=1)
ap.add_argument("--show", nargs=2)
ap.add_argument("--cases", action="store_true", help="keep the proven results in <work>/cases.c, for the console")
ap.add_argument("--no-build", action="store_true")
A = ap.parse_args()
LLVM = Path("/usr/lib/llvm-20/bin")
SIDES = {"arm": ("arm-linux-gnueabihf-", "arm", ["-Wl,--defsym=revo_zone=0x50000000"], ["-L", "/usr/arm-linux-gnueabihf", "-cpu", "cortex-a9"]),
         "mips": ("mipsel-linux-gnu-", "mipsel", [], ["-L", "/usr/mipsel-linux-gnu"])}
# A NaN made an integer is 0 on ARM, 0x7FFFFFFF on MIPS (the PS2 has no NaN). Looked at one by one.
NAN = {"MEC_fn_vInertiaCoeff"}
# Its C returns a value that is not set on one path (undef in the compiler's output): each side has its own.
UNSET = {"SND_fn_vNextElement"}
HEAD = re.compile(r'^(define|declare)\b([^@]*)@("[^"]+"|[\w.$]+)\((.*)$', re.M)
TYPES = {"float": "float", "double": "double", "void": "void", "ptr": "u32", "i64": "u64", "i32": "u32"}


def split(s: str) -> list[str] | None:
    depth, cur, out = 0, "", []
    for ch in s:
        if ch in "({[<":
            depth += 1
        elif ch in ")}]>":
            depth -= 1
            if depth < 0:
                return out + ([cur] if cur.strip() else [])
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    return None


def ctype(t: str) -> str | None:
    w = t.split()
    if not w or "byval" in t or t.strip().startswith(("[", "{", "<", "%")):
        return None
    for x in w:
        if x in ("i1", "i8", "i16"):
            return ("s" if "signext" in t else "u") + {"i1": "8", "i8": "8", "i16": "16"}[x]
        if x in TYPES:
            return ("p" if x == "ptr" else "") + TYPES[x]
    return None


def protos(side: str):
    """name -> (return, parameters) or None when the C of the test cannot call it; the functions that are defined."""
    out, defined = {}, set()
    for f in sorted((A.work / side / "ll").glob("*.guest32.ll" if side == "arm" else "*.fixed.ll")):
        for kind, ret, name, rest in HEAD.findall(f.read_text(errors="replace")):
            if " internal " in ret or name.startswith('"') or name.startswith(("llvm.", "revo_", "guest_")):
                continue
            ps = split(rest)
            r = ctype(re.sub(r"range\([^)]*\)", "", ret))
            ts = [ctype(p) for p in ps] if ps is not None else [None]
            bad = r is None or None in ts or any(p.strip() == "..." for p in ps or [])
            if kind == "define":
                defined.add(name)
            if name not in out or kind == "define":
                out[name] = None if bad else (r, tuple(ts))
    return out, defined


def symbols() -> dict[str, tuple[int, str]]:
    out = {}
    for f in (A.work / "arm" / "ll").glob("*.syms"):
        for l in f.read_text().splitlines():
            if l.strip():
                n, a, k = l.split()
                out[n] = (int(a, 16), k)
    return out


def c_of(t: str) -> str:
    return "u32" if t == "pu32" else t


def generate() -> str:
    pa, da = protos("arm")
    pm, dm = protos("mips")
    syms = symbols()
    c = ['#include "difftest_rt.h"']
    ids = {n: f"f{k}" for k, n in enumerate(sorted(set(pa) | set(da)))}
    for n, i in ids.items():
        p = pa.get(n)
        c.append(f'extern {c_of(p[0])} {i}({", ".join(map(c_of, p[1])) or "void"}) __asm__("{n}");' if p else
                 f'extern void {i}(void) __asm__("{n}");')
    # What the game's C calls and does not have: views of its own functions, or the platform.
    for n in sorted(set(pa) - da):
        p, i = pa[n], ids[n]
        if n not in pm:
            continue
        if p is None:
            c.append(f'void {i}(void) {{ t_call("{n}", 0); }}')
            continue
        ps = [f"{c_of(t)} p{k}" for k, t in enumerate(p[1])]
        head = f'{c_of(p[0])} {i}({", ".join(ps) or "void"})'
        m = re.fullmatch(r"__revo_(?:sig\w+?|view\d+|cast\w+?)__(.+)", n)
        t = pa.get(m.group(1)) if m and m.group(1) in da else None
        if t:
            ints = [f"p{k}" for k, x in enumerate(p[1]) if x not in ("float", "double")]
            floats = [f"p{k}" for k, x in enumerate(p[1]) if x in ("float", "double")]
            args = [(floats if x in ("float", "double") else ints) for x in t[1]]
            call = f'{ids[m.group(1)]}({", ".join(a.pop(0) if a else "0" for a in args)})'
            same = (p[0] in ("float", "double")) == (t[0] in ("float", "double")) and t[0] != "void"
            c.append(f'{head} {{ {"return " if p[0] != "void" and same else ""}{call}; {"" if p[0] == "void" or same else "return 0;"} }}')
        else:
            a = [f"t_bits(p{k})" if x in ("float", "double") else f"(u32)p{k}" for k, x in enumerate(p[1])]
            c.append(f'{head} {{ t_call("{n}", {len(a)}{"".join(", " + x for x in a)}); {"" if p[0] == "void" else "return 0;"} }}')
    names = []
    for n in sorted(da & dm):
        p = pa[n]
        if p is None or pm.get(n) is None or [c_of(x) for x in (p[0], *p[1])] != [c_of(x) for x in (pm[n][0], *pm[n][1])]:
            continue
        gen = {"float": "t_float", "double": "t_float", "pu32": "t_ptr"}
        args = ", ".join(f"{gen.get(t, 't_int')}({k})" for k, t in enumerate(p[1]))
        call = f"{ids[n]}({args})"
        body = f"{call}; return 0;" if p[0] == "void" else f"return t_bits({call});" if p[0] in ("float", "double") else \
            f"return (u32){call};"
        c.append(f"static u32 run_{ids[n]}(void) {{ {body} }}")
        names.append(n)
    c.append("const Test tests[] = {" + ",\n".join(f'{{"{n}", run_{ids[n]}}}' for n in names) + "};")
    c.append(f"const Test *const tests_end = tests + {len(names)};")
    table = sorted((syms[n][0], ids[n]) for n in ids if n in syms and syms[n][1] == "func")
    c.append("const Code code[] = {" + ", ".join(f"{{{a:#x}, (void *){i}}}" for a, i in table) + "};")
    c.append(f"const int ncode = {len(table)};")
    print(f"{len(da)} functions defined, {len(names)} can be called by the test")
    return "\n".join(c) + "\n"


def write_cases(cases: list[tuple]) -> None:
    (A.work / "cases.c").write_text('#include "difftest_rt.h"\nconst Case cases[] = {' + ",\n".join(
        f"{{{t}, {s}, 0x{r}, 0x{m}, 0x{c}}}" for t, s, r, m, c in cases or [(0, 0, "0", "0", "0")]) +
        f"}};\nconst int ncases = {len(cases)};\n")


def console_cases(got: dict) -> None:
    """Results that hold no address (the raw ones agree) and that do not need a process of their own."""
    names = re.findall(r'^(?:const Test tests\[\] = )?\{?\{"([\w.$]+)", run_', (A.work / "difftest_gen.c").read_text(), re.M)
    index = {n: k for k, n in enumerate(names)}
    cases = sorted(((index[n], s, *r["mips"][5:]) for (n, s), r in got.items() if len(r) == 2 and
                    r["arm"][0] == r["mips"][0] == "ok" and r["arm"][5:] == r["mips"][5:]), key=lambda c: (c[1], c[0]))
    while True:
        write_cases(cases)
        build(("arm",))
        out = run("arm", "-s").splitlines()
        lost = {(index[f[0]], int(f[1])) for f in (l.split() for l in out[:-1])}
        print(f"console: {len(cases)} cases, {len(lost)} that need a process of their own")
        if not lost:
            return
        cases = [c for c in cases if c[:2] not in lost]


def build(sides=tuple(SIDES)) -> None:
    if not (A.work / "cases.c").exists():
        write_cases([])
    gen = A.work / "difftest_gen.c"
    gen.write_text(generate())
    syms = symbols()
    functions = protos("mips")[1]
    data = A.work / "data.ld"
    data.write_text("".join(f'"{n}" = {a:#x};\n' for n, (a, k) in sorted(syms.items()) if k == "data" and n not in functions))
    for side in sides:
        cc, _, link, _ = SIDES[side]
        objs = sorted((A.work / side / "obj").glob("*.o"))
        p = subprocess.run([cc + "gcc", "-O1", "-w", "-static", "-no-pie", "-fno-builtin", "-ffp-contract=off", "-fsigned-char",
                            *(["-mno-abicalls", "-fno-pic"] if side == "mips" else ["-mcpu=cortex-a9", "-mfpu=neon"]),
                            f"-I{HERE}", HERE / "difftest_rt.c", gen, A.work / "cases.c", *objs, *([data] if side == "mips" else []),
                            "-Wl,-Ttext-segment=0x13570000", *link, "-lm", "-o", A.work / f"difftest-{side}"],
                           capture_output=True, text=True)
        if p.returncode:
            raise SystemExit(f"{side}: " + "\n".join([l for l in p.stderr.splitlines() if "warning" not in l][-25:]))


def run(side: str, *args) -> str:
    _, cpu, _, opts = SIDES[side]
    return subprocess.run([f"qemu-{cpu}", *opts, A.work / f"difftest-{side}", *map(str, args)], capture_output=True, text=True).stdout


def main() -> int:
    if not A.no_build:
        build()
    if A.show:
        a, m = (run(s, "-v", *A.show).splitlines() for s in SIDES)
        for l in a:
            print(("  " if l in m else "A ") + l)
        for l in m:
            if l not in a:
                print("M " + l)
        return 0
    n = max(2, os.cpu_count() or 2)
    jobs = [(s, seed, 1, part, n) for s in SIDES for seed in range(A.first, A.first + A.seeds) for part in range(n)]
    got = collections.defaultdict(dict)
    with cf.ThreadPoolExecutor(n) as ex:
        for j, out in zip(jobs, ex.map(lambda j: run(*j), jobs)):
            for l in out.splitlines():
                f = l.split()
                if len(f) == 10:
                    got[f[0], int(f[1])][j[0]] = f[2:]
    count, bad, proven = collections.Counter(), collections.defaultdict(list), set()
    for (name, seed), r in sorted(got.items()):
        a, m = r.get("arm"), r.get("mips")
        for x in (1, 2, 3) if a and m else ():
            if {a[x], a[x + 4]} & {m[x], m[x + 4]}:
                a[x] = m[x]  # the same bytes: a number that looks like an address was taken for one, on one side
        if a is None or m is None:
            kind = "one side missing"
        elif a[0] != "ok" and m[0] != "ok":
            kind = "both stop (" + m[0] + ")"  # made-up data; where exactly each stops is not comparable
        elif (a[0], m[0]) == ("ok", "fault"):
            kind = "reference stops alone"  # MIPS refuses unaligned accesses, ARM does them
        elif name in NAN and a[0] == m[0] == "ok" and a[:5] != m[:5]:
            kind = "NaN made an integer"
        elif name in UNSET and a[0] == m[0] == "ok" and a[2:5] == m[2:5]:
            kind = "same but for a value the C does not set"
        elif a[0] != m[0]:
            kind = f"arm {a[0]}, mips {m[0]}"
        elif a[:5] != m[:5]:
            kind = "DIFFERENT " + "+".join(w for w, x, y in zip(("return", "memory", "calls"), a[1:], m[1:]) if x != y)
        else:
            kind = "same"
            proven.add(name)
        count[kind] += 1
        if kind != "same" and not kind.startswith(("both", "reference", "NaN", "same but")):
            bad[name].append((seed, kind))
    for k, v in count.most_common():
        print(f"{v:7} {k}")
    print(f"{len({n for n, _ in got})} functions; {len(proven - set(bad))} the same on every run that ended, {len(bad)} with a difference")
    (A.work / "differences.txt").write_text("".join(f"{n} {v}\n" for n, v in sorted(bad.items())))
    if A.cases:
        console_cases(got)
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
