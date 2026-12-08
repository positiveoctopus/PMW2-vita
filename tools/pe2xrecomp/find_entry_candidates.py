"""
Cherche des points d'entrée de fonctions manqués par le désassembleur.

Usage :
    python -I tools/pe2xrecomp/find_entry_candidates.py game/PES5.exe work/pes5/disasm [--write seeds.txt]

Candidat : une valeur 32 bits alignée, trouvée dans les sections de l'exe, qui pointe
dans .text sur une adresse qui n'est pas déjà un début de fonction. Classement :
  - "trou"      : dans du code qu'aucune fonction ne couvre (jamais traduit) ;
  - "dedans"    : à l'intérieur d'une fonction, sur une frontière d'instruction ;
  - "milieu"    : au milieu d'une instruction (faux positif, écarté).
Retenus pour --write : les « trous » dont le code ressemble à un début de fonction, et
les « dedans » de forme `mov eax, imm32 ; ret` (petites fonctions-constantes), à
condition que la table qui les contient ne pointe pas ailleurs dans la même fonction
(ce qui signalerait une table de switch).
"""
import bisect
import collections
import json
import struct
import sys

import capstone
import pefile

PROLOGUES = (b"\x55\x8b\xec", b"\x83\xec", b"\x81\xec", b"\x56", b"\x57", b"\x53", b"\x51", b"\x8b\x44\x24",
             b"\x8b\x4c\x24", b"\x8b\x54\x24", b"\x6a", b"\x68", b"\xb8", b"\xa1", b"\x33\xc0", b"\xd9", b"\xdd",
             b"\x8b\x81", b"\x8b\x41", b"\xc3", b"\xc2", b"\xe9")


def main() -> int:
    exe, ddir = sys.argv[1], sys.argv[2]
    out = sys.argv[sys.argv.index("--write") + 1] if "--write" in sys.argv else None
    pe = pefile.PE(exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    text = next(s for s in pe.sections if s.Name.startswith(b".text"))
    t_lo = base + text.VirtualAddress
    t_hi = t_lo + text.Misc_VirtualSize
    tbytes = text.get_data()[: text.Misc_VirtualSize]

    funcs = json.load(open(f"{ddir}/functions.json"))
    rng = sorted((int(f["start"], 16), int(f["end"], 16)) for f in funcs)
    starts = [r[0] for r in rng]
    fset = set(starts)

    # Références : valeurs 32 bits alignées dans toutes les sections chargées.
    refs = collections.defaultdict(list)   # cible -> [(va de la case, section)]
    for s in pe.sections:
        data = s.get_data()
        name = s.Name.rstrip(b"\0").decode()
        for off in range(0, len(data) - 3, 4):
            v = struct.unpack_from("<I", data, off)[0]
            if t_lo <= v < t_hi and v not in fset:
                refs[v].append((base + s.VirtualAddress + off, name))

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    boundaries_cache = {}

    def owner(a):
        i = bisect.bisect_right(starts, a) - 1
        if i >= 0 and rng[i][0] <= a < rng[i][1]:
            return rng[i]
        return None

    def boundaries(f):
        if f not in boundaries_cache:
            s, e = f
            bset = set()
            for ins in md.disasm(tbytes[s - t_lo:e - t_lo], s):
                bset.add(ins.address)
            boundaries_cache[f] = bset
        return boundaries_cache[f]

    def after_end(v):
        """Le code précédent se termine-t-il (ret, ret n, remplissage int3/nop) ?"""
        o = v - t_lo
        return (o >= 1 and tbytes[o - 1] in (0xC3, 0xCC, 0x90)) or (o >= 3 and tbytes[o - 3] == 0xC2)

    def strong_start(code):
        tiny = len(code) >= 6 and code[0] == 0xB8 and code[5] == 0xC3          # mov eax, imm32 ; ret
        frame = code.startswith(b"\x55\x8b\xec")                                 # push ebp ; mov ebp, esp
        return tiny or frame

    def u32_at(va):
        try:
            return struct.unpack("<I", pe.get_data(va - base, 4))[0]
        except Exception:
            return None

    def in_switch_table(slot, f):
        """Forme d'une table de switch : >= 3 cases consécutives pointant dans la même fonction."""
        if f is None:
            return False
        inside = lambda va: (lambda w: w is not None and f[0] <= w < f[1])(u32_at(va))
        return (inside(slot - 4) and inside(slot + 4)) or (inside(slot + 4) and inside(slot + 8)) or \
               (inside(slot - 4) and inside(slot - 8))

    cats = collections.Counter()
    keep, examples = [], collections.defaultdict(list)
    for v, where in refs.items():
        f = owner(v)
        code = tbytes[v - t_lo: v - t_lo + 8]
        if f is None:
            cat = "trou"
            ok = strong_start(code) and after_end(v)
        elif v in boundaries(f):
            cat = "dedans"
            ok = strong_start(code) and after_end(v) and not any(in_switch_table(s, f) for s, _ in where)
        else:
            cat, ok = "milieu", False
        cats[cat] += 1
        if ok:
            keep.append(v)
            if len(examples[cat]) < 6:
                examples[cat].append(f"{v:#x} (réf. {where[0][1]} {where[0][0]:#x})")

    print("Adresses de .text référencées, hors débuts de fonction :", sum(cats.values()))
    for c, n in cats.most_common():
        print(f"  {c:<7} {n:>6}")
    print(f"Retenues comme points d'entrée : {len(keep)}")
    for c, ex in examples.items():
        print(f"  exemples ({c}) : {', '.join(ex)}")
    if out:
        with open(out, "a", encoding="utf-8") as fh:
            for v in sorted(keep):
                fh.write(f"0x{v:08X}\n")
        print(f"-> ajoutées à {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
