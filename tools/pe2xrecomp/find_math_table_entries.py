"""
Points d'entrée des cas particuliers de la bibliothèque mathématique x87 du jeu.

Usage :
    python -I tools/pe2xrecomp/find_math_table_entries.py game/PES5.exe work/pes5/disasm [--write seeds.txt]

Les fonctions mathématiques de la bibliothèque C de Microsoft (pow, atan2…) classent leurs
opérandes (fxam : zéro, infini, NaN, dénormalisé…), puis sautent par `jmp [ebx]` vers le
traitement du cas : ebx = table de la fonction + 0x10 + décalage tiré d'une petite table
de correspondance (xlat). Ces cibles ne sont atteintes que pour des valeurs particulières :
le désassembleur ne les voit pas, et la traduction s'arrête le jour où une partie en
rencontre une (« appel indirect vers 0x008A6914 : aucune fonction traduite »).

On prend les tables connues (registre edx passé aux répartiteurs 0x8A6810, un opérande,
et 0x8A6877, deux opérandes), on calcule tous les décalages possibles et on lit chaque
cible. Les cibles qui ne sont pas déjà des débuts de fonctions sont écrites comme points
d'entrée.
"""
import json
import struct
import sys

import pefile

XLAT = 0xC3EE4C                 # table de correspondance (mov ebx, 0xc3ee4c ; xlatb)
TABLES_2 = [0xC3E610]           # tables passées au répartiteur à deux opérandes
CODE_LO, CODE_HI = 0x00401000, 0x00900000


def main() -> int:
    exe, ddir = sys.argv[1], sys.argv[2]
    out = sys.argv[sys.argv.index("--write") + 1] if "--write" in sys.argv else None
    pe = pefile.PE(exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase

    def read(va: int, n: int) -> bytes:
        return pe.get_data(va - base, n)

    xl = read(XLAT, 16)
    one = sorted({struct.unpack("b", xl[n:n + 1])[0] for n in range(16)})
    two = sorted({struct.unpack("b", bytes([(xl[a] | (xl[b] << 2)) & 0xFF]))[0] for a in range(16) for b in range(16)})
    print(f"table xlat : {' '.join(f'{v:02X}' for v in xl)}")
    print(f"décalages possibles : un opérande {one}, deux opérandes {two}")

    starts = {int(f["start"], 16) for f in json.load(open(f"{ddir}/functions.json"))}
    seeds = set()
    for t in TABLES_2:
        for off in two:
            va = t + 0x10 + off
            (target,) = struct.unpack("<I", read(va, 4))
            ok = CODE_LO <= target < CODE_HI
            state = "connue" if target in starts else "NOUVELLE" if ok else "hors du code"
            print(f"  table 0x{t:08X} + 0x10 + {off:3d} -> 0x{target:08X} ({state})")
            if ok and target not in starts:
                seeds.add(target)
    print(f"{len(seeds)} point(s) d'entrée à ajouter : {' '.join(f'0x{s:08X}' for s in sorted(seeds))}")
    if out:
        with open(out, "a") as f:
            for s in sorted(seeds):
                f.write(f"0x{s:08X}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
