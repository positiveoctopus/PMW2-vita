"""
Trouve les fonctions manquées en regardant les tables de pointeurs de fonctions.

Usage :
    python -I tools/pe2xrecomp/find_table_entries.py game/PES5.exe work/pes5/disasm [--write seeds.txt]

Principe : une suite d'au moins MIN_RUN valeurs 32 bits consécutives, dans .rdata ou
.data, qui pointent toutes dans .text, et dont la majorité (>= KNOWN_RATIO) sont déjà des
débuts de fonctions connus, est une table de pointeurs de fonctions (table de méthodes
C++, table de gestionnaires…). Ses autres entrées sont presque certainement des
fonctions que le désassembleur a manquées : on les propose comme points d'entrée, à
condition qu'elles tombent sur une frontière d'instruction plausible (pas au milieu
d'une instruction d'une fonction connue).
"""
import bisect
import json
import struct
import sys

import capstone
import pefile

MIN_RUN = 3
KNOWN_RATIO = 0.6


def main() -> int:
    exe, ddir = sys.argv[1], sys.argv[2]
    out = sys.argv[sys.argv.index("--write") + 1] if "--write" in sys.argv else None
    pe = pefile.PE(exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    text = next(s for s in pe.sections if s.Name.startswith(b".text"))
    t_lo, t_hi = base + text.VirtualAddress, base + text.VirtualAddress + text.Misc_VirtualSize
    tbytes = text.get_data()[: text.Misc_VirtualSize]

    funcs = json.load(open(f"{ddir}/functions.json"))
    rng = sorted((int(f["start"], 16), int(f["end"], 16)) for f in funcs)
    starts = [r[0] for r in rng]
    fset = set(starts)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)

    def at_boundary(a):
        """Faux si `a` tombe au milieu d'une instruction de la fonction qui le couvre."""
        i = bisect.bisect_right(starts, a) - 1
        if i < 0 or not (rng[i][0] <= a < rng[i][1]):
            return True                      # dans un trou : pas de contradiction
        s, e = rng[i]
        for ins in md.disasm(tbytes[s - t_lo:min(e, a + 16) - t_lo], s):
            if ins.address == a:
                return True
            if ins.address > a:
                return False
        return False

    found, tables = {}, 0
    for s in pe.sections:
        name = s.Name.rstrip(b"\0").decode()
        if name not in (".rdata", ".data"):
            continue
        data = s.get_data()
        n = len(data) // 4
        vals = struct.unpack_from(f"<{n}I", data, 0)
        i = 0
        while i < n:
            j = i
            while j < n and t_lo <= vals[j] < t_hi:
                j += 1
            run = vals[i:j]
            if len(run) >= MIN_RUN:
                known = sum(1 for v in run if v in fset)
                if known / len(run) >= KNOWN_RATIO:
                    tables += 1
                    for k, v in enumerate(run):
                        if v not in fset and at_boundary(v):
                            found.setdefault(v, base + s.VirtualAddress + 4 * (i + k))
            i = max(j, i + 1)

    print(f"Tables de pointeurs de fonctions : {tables} ; entrées inconnues retenues : {len(found)}")
    for v in sorted(found)[:15]:
        print(f"  0x{v:08X}  (table en 0x{found[v]:08X})")
    if out:
        with open(out, "a", encoding="utf-8") as fh:
            for v in sorted(found):
                fh.write(f"0x{v:08X}\n")
        print(f"-> ajoutées à {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
