"""
Découpe le recompiled.c géant produit par xboxrecomp en lots compilables.

Usage :
    python -I tools/pe2xrecomp/split_c.py work/pes5/c/recompiled.c work/pes5/c/split [taille_lot_Mo]

Chaque lot reprend l'en-tête (#include et déclarations de toutes les fonctions),
puis une suite de fonctions entières. Écrit aussi index.json :
{lot: {"functions": n, "x86_bytes": n, "x86_insns": n}}.
"""
import json
import os
import re
import sys

FUNC_RE = re.compile(r"^void (sub_[0-9A-F]+|xbe_entry_point)\(void\)$")
ORIG_RE = re.compile(r"Original: 0x[0-9A-Fa-f]+ - 0x[0-9A-Fa-f]+ \((\d+) bytes, (\d+) insns\)")


def main() -> int:
    src, out_dir = sys.argv[1], sys.argv[2]
    chunk_bytes = int(float(sys.argv[3]) * 1e6) if len(sys.argv) > 3 else 4_000_000
    os.makedirs(out_dir, exist_ok=True)

    with open(src, encoding="utf-8", errors="replace") as f:
        lines = f.readlines()

    # Fin de l'en-tête : début du commentaire de la première fonction.
    first = next(i for i, l in enumerate(lines) if FUNC_RE.match(l.rstrip("\n")))
    head_end = first
    while head_end > 0 and not lines[head_end - 1].startswith("/**"):
        head_end -= 1
    head_end -= 1
    header = "".join(lines[:head_end])

    # Débuts de blocs fonction (commentaire « /** » qui précède chaque définition).
    starts = []
    for i in range(head_end, len(lines)):
        if FUNC_RE.match(lines[i].rstrip("\n")):
            j = i
            while j > 0 and not lines[j - 1].startswith("/**"):
                j -= 1
            starts.append(j - 1)
    starts.append(len(lines))

    index, chunk, size, n, xb, xi, k = {}, [], 0, 0, 0, 0, 0

    def flush():
        nonlocal chunk, size, n, xb, xi, k
        if not chunk:
            return
        name = f"part_{k:03d}.c"
        with open(os.path.join(out_dir, name), "w", encoding="utf-8") as out:
            out.write(header)
            out.writelines(chunk)
        index[name] = {"functions": n, "x86_bytes": xb, "x86_insns": xi}
        chunk, size, n, xb, xi, k = [], 0, 0, 0, 0, k + 1

    for a, b in zip(starts, starts[1:]):
        block = lines[a:b]
        m = ORIG_RE.search("".join(block[:6]))
        if m:
            xb += int(m.group(1))
            xi += int(m.group(2))
        chunk.extend(block)
        size += sum(len(l) for l in block)
        n += 1
        if size >= chunk_bytes:
            flush()
    flush()

    with open(os.path.join(out_dir, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f, indent=1)
    print(f"{len(starts) - 1} fonctions -> {len(index)} lots dans {out_dir} (en-tête : {len(header) / 1e6:.1f} Mo)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
