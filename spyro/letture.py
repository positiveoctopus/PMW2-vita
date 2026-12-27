"""Which game files the last run read, and whether spyro/ritaglio.py includes them.  python3 -I spyro/letture.py"""
import re
import runpy
from pathlib import Path

root = Path(__file__).resolve().parent.parent
cut = runpy.run_path(str(root / "spyro/ritaglio.py"))
files = cut["entries"](root / "game/spyro/Spyro/Binary/_bin_xb/BuildData")
archive, seen = 0, {}
for line in open(root / "work/spyro/run/log", errors="replace"):
    m = re.search(r"FILELIST\.00(\d).*opts 0x48", line)
    if m:
        archive = int(m[1])
    m = re.search(r"\[READ\].*@(\d+) want=(\d+)", line)
    if m:
        for a, at, size, name in files:
            if a == archive and at <= int(m[1]) < at + size:
                seen[name] = seen.get(name, 0) + int(m[2])
for name, n in seen.items():
    print(f"{n:>10,}  {name}{'' if cut['wanted'](name) else '   <-- non inviato'}")
