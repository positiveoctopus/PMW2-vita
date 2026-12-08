"""
Génère les tables dont le runtime a besoin, à partir des lots C traduits.

Usage :
    python -I tools/pe2xrecomp/gen_tables.py work/pes5/c/split work/pes5/gen

Écrit dans le dossier de sortie :
  - dispatch_table.c : tableau trié {adresse x86, fonction C} de toutes les fonctions
                       traduites, pour les appels indirects (recherche dichotomique) ;
  - missing_decls.h  : déclarations des fonctions appelées mais jamais définies
                       (sauts vers le milieu d'une autre fonction, données prises pour
                       du code…), à inclure de force dans chaque lot ;
  - missing_stubs.c  : un « bouchon bruyant » pour chacune : s'il est atteint, il
                       signale l'adresse et arrête le programme.
"""
import os
import re
import sys

DEF_RE = re.compile(r"^void (sub_([0-9A-F]{8}))\(void\)$", re.M)
ENTRY_RE = re.compile(r"^void xbe_entry_point\(void\)$", re.M)
REF_RE = re.compile(r"\b(sub_([0-9A-F]{8}))\b")
ORIG_RE = re.compile(r"\* (xbe_entry_point)\n \* Original: 0x([0-9A-Fa-f]{8})")


def main() -> int:
    src_dir, out_dir = sys.argv[1], sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)
    defined, referenced = {}, set()
    entry_va = None
    for name in sorted(os.listdir(src_dir)):
        if not name.endswith(".c"):
            continue
        text = open(os.path.join(src_dir, name), encoding="utf-8", errors="replace").read()
        for m in DEF_RE.finditer(text):
            defined[m.group(1)] = int(m.group(2), 16)
        if ENTRY_RE.search(text):
            m = ORIG_RE.search(text)
            entry_va = int(m.group(2), 16) if m else None
        referenced.update(m.group(1) for m in REF_RE.finditer(text))

    missing = sorted(referenced - set(defined))

    with open(os.path.join(out_dir, "missing_decls.h"), "w", encoding="utf-8") as f:
        f.write("/* Généré par gen_tables.py : fonctions appelées mais non définies. */\n")
        for s in missing:
            f.write(f"void {s}(void);\n")

    with open(os.path.join(out_dir, "missing_stubs.c"), "w", encoding="utf-8") as f:
        f.write("/* Généré par gen_tables.py : bouchons bruyants. */\n")
        f.write("#include <stdint.h>\nvoid host_missing_function(uint32_t va);\n")
        for s in missing:
            f.write(f"void {s}(void) {{ host_missing_function(0x{s[4:]}u); }}\n")

    entries = sorted(defined.items(), key=lambda kv: kv[1])
    with open(os.path.join(out_dir, "dispatch_table.c"), "w", encoding="utf-8") as f:
        f.write("/* Généré par gen_tables.py : adresse x86 -> fonction C traduite. */\n")
        f.write("#include <stdint.h>\n#include \"host_dispatch.h\"\n")
        for s, _ in entries:
            f.write(f"void {s}(void);\n")
        if entry_va is not None:
            f.write("void xbe_entry_point(void);\n")
        all_entries = entries + ([("xbe_entry_point", entry_va)] if entry_va is not None else [])
        all_entries.sort(key=lambda kv: kv[1])
        f.write(f"const uint32_t host_dispatch_count = {len(all_entries)}u;\n")
        f.write("const HostDispatchEntry host_dispatch_table[] = {\n")
        for s, va in all_entries:
            f.write(f"  {{0x{va:08X}u, {s}}},\n")
        f.write("};\n")

    print(f"{len(defined)} fonctions définies (+ point d'entrée 0x{entry_va or 0:08X}), "
          f"{len(referenced)} référencées, {len(missing)} bouchons générés -> {out_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
