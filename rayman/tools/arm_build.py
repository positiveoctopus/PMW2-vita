#!/usr/bin/env python3
"""Compiles the game's C (the PC port's build/guest/host/*.i) for 32-bit ARM, through the guest32 pass.

  arm_build.py --port <checkout of rayman2-revolution-pc, built once> --out <dir> [--target linux|vita]

linux is for tests under qemu-arm; vita gives objects for the PS Vita (same code generation, bare-metal triple).
mips is the reference of the tests: the PS2's CPU family, plain pointers, no guest32 pass (difftest.py).
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import os
import re
import subprocess
import sys
from pathlib import Path

ap = argparse.ArgumentParser()
ap.add_argument("--port", type=Path, required=True)
ap.add_argument("--out", type=Path, required=True)
ap.add_argument("--plugin", type=Path, help="Guest32.so (not for mips)")
ap.add_argument("--target", choices=("linux", "vita", "mips"), default="linux")
ap.add_argument("--llvm", type=Path, default=Path("/usr/lib/llvm-20/bin"))
ap.add_argument("--only", nargs="*")
ap.add_argument("--plain", action="store_true", help="no guest32 pass: only to compare the size of the code")
ap.add_argument("--opt", default="-O2")
A = ap.parse_args()

sys.path[:0] = [str(A.port / "tools" / "native"), str(A.port / "tools")]
import irfix  # noqa: E402
import link_plan  # noqa: E402
import ptr32  # noqa: E402
import zone  # noqa: E402

MIPS = A.target == "mips"
CPU = ["-march=mips32r2", "-mhard-float", "-mno-abicalls", "-mno-gpopt", "-G0"] if MIPS else ["-mcpu=cortex-a9", "-mfpu=neon", "-mfloat-abi=hard", "-mthumb"]
TRIPLE = {"linux": "armv7a-linux-gnueabihf", "vita": "armv7a-none-eabihf",
          "mips": "mipsel-linux-gnu"}[A.target]
# As on the PS2: char is signed, an enum is an int.
CFLAGS = [f"--target={TRIPLE}", *CPU, "-O1", "-g0", "-fno-pic", "-fsigned-char", "-fno-short-enums", "-fno-strict-aliasing",
          "-ffreestanding", "-fno-builtin", "-fno-common", "-w", "-fno-stack-protector", "-ffp-contract=off",
          # Some functions read locals they have not set: the same value everywhere.
          "-ftrivial-auto-var-init=zero", "-fms-extensions", "-Wno-error=implicit-function-declaration", "-Wno-error=int-conversion",
          "-Wno-error=incompatible-pointer-types", "-Wno-error=return-type", "-Wno-error=implicit-int", "-fforce-enable-int128"]
CODEGEN = [f"--target={TRIPLE}", *CPU, A.opt, "-fno-pic", "-ffp-contract=off", "-ffunction-sections", "-w"]
NAMES = re.compile(rf"^@({zone.NAME}) = |^(?:declare|define)\b[^@]*@({zone.NAME})\(", re.M)


# The game's calls to the C library take guest addresses, the compiler's own (memcpy...) real ones: two names.
LIBC = ("acosf atan2f atanf atoi atol cosf fabsf index malloc realloc memalign memcmp memcpy memmove memset powf qsort rand "
        "rindex sinf sprintf sqrtf srand strcasecmp strcmp strcpy strlen strlwr strncat strncmp strncpy strstr strtok "
        "strupr tanf __floatdisf printf").split()
LIBC_REF = re.compile(rf"@({'|'.join(LIBC)})(?![\w.$])")


def run(cmd: list, stage: str) -> None:
    p = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if p.returncode:
        lines = [l for l in p.stderr.splitlines() if "rror" in l] or p.stderr.splitlines()[:3]
        raise RuntimeError(f"{stage}: {' | '.join(lines[:2])[:400]}")
    run.last = p.stderr


def unit(src: Path) -> tuple[str, str, str]:
    d = A.out / "ll"
    raw, fixed, low, obj = d / f"{src.stem}.ll", d / f"{src.stem}.fixed.ll", d / f"{src.stem}.guest32.ll", A.out / "obj" / f"{src.stem}.o"
    try:
        cxx = 'extern "C"' in src.read_text(errors="replace")
        lang = ["-x", "c++", "-fno-exceptions", "-fno-rtti", "-fno-strict-return"] if cxx else ["-x", "c"]
        run([A.llvm / "clang", *CFLAGS, *lang, "-S", "-emit-llvm", src, "-o", raw], "clang")
        ir = raw.read_text()
        syms = []
        for m in NAMES.finditer(ir):
            n = (m.group(1) or m.group(2)).strip('"')
            s = (int(n, 16), False) if re.fullmatch(r"0x[0-9a-fA-F]+", n) else zone.look(n)
            if s:
                syms.append(f"{n} {s[0]:#x} {'func' if s[1] else 'data'}")
        (d / f"{src.stem}.syms").write_text(LIBC_REF.sub(r"guest_\1", "\n".join("@" + x for x in syms)).replace("@", "") + "\n")
        # The port's own repairs: narrow arguments, loops that let other threads run, the PS2's divisions.
        text, _, _ = irfix.fix(ir, ptr32.extensions(ptr32.parse(src, cxx)))
        fixed.write_text(LIBC_REF.sub(r"@guest_\1", text))
        if MIPS or A.plain:
            run([A.llvm / "clang", *CODEGEN, "-c", "-x", "ir", fixed, "-o", obj], "codegen")
            return src.stem, "", ""
        run([A.llvm / "opt", f"-load-pass-plugin={A.plugin}", f"-load={A.plugin}", "-passes=guest32,verify",
             f"-guest32-symbols={d / (src.stem + '.syms')}", "-S", fixed, "-o", low], "guest32")
        stats = run.last.strip().splitlines()[-1]
        run([A.llvm / "clang", *CODEGEN, "-c", "-x", "ir", low, "-o", obj], "codegen")
        return src.stem, "", stats
    except Exception as e:
        return src.stem, str(e) or repr(e), ""


def main() -> int:
    (A.out / "ll").mkdir(parents=True, exist_ok=True)
    (A.out / "obj").mkdir(exist_ok=True)
    srcs = [s for s in sorted((A.port / "build" / "guest" / "host").glob("*.i")) if not s.name.startswith(link_plan.RW3)]
    if A.only:
        srcs = [s for s in srcs if any(o in s.name for o in A.only)]
    zone.symbols()
    with cf.ProcessPoolExecutor(os.cpu_count()) as ex:
        res = list(ex.map(unit, srcs))
    bad = [r for r in res if r[1]]
    total: dict[str, int] = {}
    for _, _, s in res:
        for k, v in re.findall(r"(\w+) (\d+)", s):
            total[k] = total.get(k, 0) + int(v)
    print(f"{A.target}: {len(res) - len(bad)}/{len(res)} units", total)
    for n, e, _ in bad[:25]:
        print(f"  {n}: {e}")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
