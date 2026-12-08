"""
Trouve les pointeurs de fonctions passés comme constantes dans le code (push offset f,
mov [x], offset f, mov reg, offset f) que le désassembleur a écartés parce que la cible
tombait dans l'étendue (parfois erronée) d'une autre fonction.

Usage :
    python -I tools/pe2xrecomp/find_imm_entries.py game/PES5.exe work/pes5/disasm [--write seeds.txt]

Dans du code MSVC, une adresse de .text utilisée comme valeur immédiate est presque
toujours un pointeur de fonction (rappel, gestionnaire) : les tables de switch passent
par des déplacements mémoire, pas par des immédiats. On retient la cible si :
  - elle n'est pas déjà un début de fonction ;
  - le code à cette adresse se décode proprement sur au moins 4 instructions ;
  - l'instruction qui la référence est un push / mov (pas un cmp ou une arithmétique).
"""
import bisect
import collections
import json
import sys

import capstone
import pefile
from capstone import x86 as cx

BAD = {"(bad)", "int3", "hlt", "in", "out", "insb", "insd", "outsb", "outsd", "arpl", "bound", "les", "lds",
       "into", "iretd", "lcall", "ljmp"}


def main() -> int:
    exe, ddir = sys.argv[1], sys.argv[2]
    out = sys.argv[sys.argv.index("--write") + 1] if "--write" in sys.argv else None
    pe = pefile.PE(exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    text = next(s for s in pe.sections if s.Name.startswith(b".text"))
    t_lo, t_hi = base + text.VirtualAddress, base + text.VirtualAddress + text.Misc_VirtualSize
    tb = text.get_data()[: text.Misc_VirtualSize]
    funcs = json.load(open(f"{ddir}/functions.json"))
    fset = {int(f["start"], 16) for f in funcs}
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True

    def decodes_cleanly(a, n=4):
        k = 0
        for ins in md.disasm(tb[a - t_lo:a - t_lo + 64], a):
            if ins.mnemonic in BAD:
                return False
            k += 1
            if k >= n or ins.mnemonic in ("ret", "jmp"):
                return True
        return False

    FIRST_OK = ("push", "sub", "mov", "call", "xor", "lea", "fld", "test", "cmp", "and", "or", "movzx", "jmp")

    def looks_like_start(a):
        """Début de fonction plausible : aligné sur 16 (habitude de MSVC), pas un nombre
        rond (5 000 000, 0x7FF000…), et une première instruction de prologue courante."""
        if a % 16 != 0 or a % 0x1000 == 0 or a % 1000 == 0:
            return False
        first = next(md.disasm(tb[a - t_lo:a - t_lo + 16], a), None)
        if first is None or first.mnemonic not in FIRST_OK:
            return False
        return "byte ptr [eax], al" not in first.op_str

    found = {}
    kinds = collections.Counter()
    for f in funcs:
        s, e = int(f["start"], 16), int(f["end"], 16)
        if e - s > 0x20000:
            continue
        for ins in md.disasm(tb[s - t_lo:e - t_lo], s):
            if ins.mnemonic not in ("push", "mov"):
                continue
            # mov registre, constante : souvent un nombre servant à un calcul -> écarté.
            if ins.mnemonic == "mov" and ins.operands and ins.operands[0].type == cx.X86_OP_REG:
                continue
            for op in ins.operands:
                if op.type != cx.X86_OP_IMM:
                    continue
                v = op.imm & 0xFFFFFFFF
                if t_lo <= v < t_hi and v not in fset and v not in found and looks_like_start(v) \
                        and decodes_cleanly(v):
                    found[v] = ins.address
                    kinds[ins.mnemonic] += 1

    print(f"Constantes pointant dans le code, hors débuts de fonction : {len(found)} ({dict(kinds)})")
    for v in sorted(found)[:12]:
        print(f"  0x{v:08X}  (référencée en 0x{found[v]:08X})")
    if out:
        with open(out, "a", encoding="utf-8") as fh:
            for v in sorted(found):
                fh.write(f"0x{v:08X}\n")
        print(f"-> ajoutées à {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
