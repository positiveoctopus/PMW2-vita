"""
pe_adapter.py : fait accepter un exe Windows (PE 32 bits) au pipeline de xboxrecomp,
qui n'attend que des exe Xbox (XBE).

Principe : xboxrecomp ne dépend du format XBE qu'à quelques endroits (lecture des
sections, du point d'entrée et de la table des imports). On remplace ces
fonctions à l'exécution par des équivalents qui lisent le PE avec pefile. Le
dépôt de xboxrecomp (tools/research/xboxrecomp) n'est pas modifié.

Correspondance PE -> XBE :
  - sections PE        -> sections (adresse virtuelle absolue = ImageBase + RVA)
  - point d'entrée PE  -> entry_point
  - cases de l'IAT     -> « kernel imports » (un appel `call [case]` a la même
                          forme qu'un appel au noyau Xbox via sa table de thunks)
"""
from __future__ import annotations

import sys
from pathlib import Path

import json
import os

import pefile

XBOXRECOMP_ROOT = Path(__file__).resolve().parents[1] / "research" / "xboxrecomp"

# Sections de données qu'un exe PC peut avoir et que xboxrecomp ne connaît pas
# (sans cela, .rsrc serait traitée comme du code).
EXTRA_DATA_SECTIONS = frozenset({".rsrc", ".idata", ".edata", ".reloc", ".tls", ".bss", ".brick", ".import"})

SCN_CODE, SCN_EXEC, SCN_WRITE = 0x20, 0x20000000, 0x80000000


def _flags_text(ch: int) -> str:
    return ("R" if ch & 0x40000000 else "-") + ("W" if ch & SCN_WRITE else "-") + ("X" if ch & SCN_EXEC else "-")


def pe_analysis(pe_path: str) -> dict:
    """Décrit un PE dans le format de l'« analysis JSON » de tools.xbe_parser."""
    pe = pefile.PE(pe_path)
    if pe.FILE_HEADER.Machine != 0x14C or pe.OPTIONAL_HEADER.Magic != 0x10B:
        raise ValueError(f"{pe_path} n'est pas un exe Windows x86 32 bits")
    base = pe.OPTIONAL_HEADER.ImageBase

    sections = []
    # PMW2: everything (code, rdata, data) sits in one merged section ".sforce"; present it as the
    # original MSVC sections so the disassembler only scans code. Boundaries in SPLIT (RVA).
    SPLIT = {".sforce": [(".text", 0x1000, 0x247000, 0x60000020),
                         (".rdata", 0x247000, 0x263000, 0x40000040),
                         (".data", 0x263000, None, 0xC0000040)]}
    if pe.FILE_HEADER.TimeDateStamp != 0x306BA06D:   # these boundaries are PMW2.exe's, not every StarForce game's
        SPLIT = {}
    for s in pe.sections:
        name = s.Name.rstrip(b"\x00").decode("latin-1")
        if name in SPLIT:
            end_all = s.VirtualAddress + (s.Misc_VirtualSize or s.SizeOfRawData)
            raw_end = s.VirtualAddress + s.SizeOfRawData
            for nm, a, b, ch in SPLIT[name]:
                b = b or end_all
                sections.append({
                    "name": nm, "virtual_addr": hex(base + a), "virtual_size": b - a,
                    "raw_addr": hex(s.PointerToRawData + a - s.VirtualAddress),
                    "raw_size": max(0, min(b, raw_end) - a),
                    "writable": bool(ch & SCN_WRITE), "executable": bool(ch & SCN_CODE),
                    "flags": _flags_text(ch)})
            continue

        name = s.Name.rstrip(b"\x00").decode("latin-1")
        ch = s.Characteristics
        executable = bool(ch & (SCN_EXEC | SCN_CODE)) and name not in EXTRA_DATA_SECTIONS
        vsize = s.Misc_VirtualSize or s.SizeOfRawData
        sections.append({
            "name": name,
            "virtual_addr": hex(base + s.VirtualAddress),
            "virtual_size": vsize,
            "raw_addr": hex(s.PointerToRawData),
            # Le remplissage d'alignement du fichier au-delà de la taille virtuelle
            # n'appartient pas à la section : on ne le présente pas comme du contenu.
            "raw_size": min(s.SizeOfRawData, vsize),
            "writable": bool(ch & SCN_WRITE),
            "executable": executable,
            "flags": _flags_text(ch),
        })

    imports = []
    for entry in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
        dll = entry.dll.decode("latin-1").lower()
        dll = dll[:-4] if dll.endswith(".dll") else dll
        for imp in entry.imports:
            fname = imp.name.decode("latin-1") if imp.name else f"ord{imp.ordinal}"
            imports.append({
                "ordinal": len(imports),
                "name": f"{dll}_{fname}",
                "thunk_addr": hex(imp.address),
                "dll": dll,
                "function": fname,
            })

    # imports of code merged into the image (PMW2: patch.dll, see tools/pmw2/flatten.py)
    side = pe_path + ".imports.json"
    if os.path.exists(side):
        for imp in json.load(open(side, encoding="utf-8")):
            imports.append({"ordinal": len(imports), "name": f"{imp['dll']}_{imp['function']}",
                            "thunk_addr": imp["thunk_addr"], "dll": imp["dll"], "function": imp["function"]})

    iat = pe.OPTIONAL_HEADER.DATA_DIRECTORY[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IAT"]]
    return {
        "format": "PE32",
        "base_address": hex(base),
        "image_size": pe.OPTIONAL_HEADER.SizeOfImage,
        "entry_point": hex(base + pe.OPTIONAL_HEADER.AddressOfEntryPoint),
        "kernel_thunk_addr": hex(base + iat.VirtualAddress) if iat.VirtualAddress else "0x0",
        "sections": sections,
        "kernel_imports": imports,
    }


def install(pe_path: str) -> dict:
    """Branche le PE sur xboxrecomp. À appeler avant d'utiliser ses modules."""
    root = str(XBOXRECOMP_ROOT)
    if root not in sys.path:
        sys.path.insert(0, root)

    from tools.disasm import config as dcfg
    from tools.disasm import disasm as ddisasm
    from tools.disasm import loader as dloader
    from tools.recomp import config as rcfg

    an = pe_analysis(pe_path)
    pe_path = str(Path(pe_path).resolve())
    entry = int(an["entry_point"], 16)
    thunks = int(an["kernel_thunk_addr"], 16)
    secs = an["sections"]

    # 1. Listes de sections de données
    dcfg._DATA_SECTION_NAMES = frozenset(dcfg._DATA_SECTION_NAMES | EXTRA_DATA_SECTIONS)
    dloader.DATA_SECTION_NAMES = frozenset(dloader.DATA_SECTION_NAMES | EXTRA_DATA_SECTIONS)
    rcfg.FORCE_DATA_SECTIONS = set(rcfg.FORCE_DATA_SECTIONS) | set(EXTRA_DATA_SECTIONS)

    # 2. Configuration du désassembleur
    def disasm_configure(_path):
        dcfg._install(
            [(s["name"], int(s["virtual_addr"], 16), s["virtual_size"]) for s in secs if s["raw_size"] > 0],
            entry, thunks, an["image_size"], pe_path)
    dcfg.configure_from_xbe = disasm_configure

    # 3. Configuration du traducteur
    def recomp_configure(_path):
        rcfg._install(
            [rcfg.Section(name=s["name"], va=int(s["virtual_addr"], 16), va_size=s["virtual_size"],
                          raw_addr=int(s["raw_addr"], 16), raw_size=s["raw_size"], is_code=s["executable"])
             for s in secs],
            entry, thunks, pe_path)
    rcfg.configure_from_xbe = recomp_configure

    # 4. Chargeur d'image (sans la vérification de la signature « XBEH »)
    def load_image(_path, analysis_json=None):
        img = dloader.BinaryImage(
            filepath=pe_path,
            raw_data=Path(pe_path).read_bytes(),
            base_address=int(an["base_address"], 16),
            image_size=an["image_size"],
            entry_point=entry,
            kernel_thunk_addr=thunks,
            sections=[dloader.SectionInfo(
                name=s["name"], virtual_addr=int(s["virtual_addr"], 16), virtual_size=s["virtual_size"],
                raw_addr=int(s["raw_addr"], 16), raw_size=s["raw_size"], writable=s["writable"],
                executable=s["executable"], flags=s["flags"]) for s in secs],
            kernel_imports=[dloader.KernelImport(ordinal=i["ordinal"], name=i["name"],
                                                 thunk_addr=int(i["thunk_addr"], 16))
                            for i in an["kernel_imports"]],
        )
        return img
    dloader.load_image = load_image
    ddisasm.load_image = load_image

    _raise_jump_table_cap(2048)
    return an


def _raise_jump_table_cap(cap: int) -> None:
    """Relève le plafond de 256 entrées des tables de switch du traducteur.

    PES5 a des switch dont la table dépasse 256 entrées (sub_00AC1AE0 : index 381
    observé à l'exécution). Au-delà du plafond, les cas manquants deviennent des sauts
    dynamiques vers des adresses qui ne sont pas des fonctions, d'où un arrêt. La
    lecture d'une table reste bornée par la première entrée hors de la fonction.
    """
    import inspect
    from tools.recomp import lifter as rlifter
    from tools.recomp import translator as rtrans

    L = rlifter.Lifter
    L._read_jump_table.__defaults__ = (cap,)
    L._read_jump_table_backward.__defaults__ = (cap,)

    # discover_jump_table_entries contient « table + 4 * 256 » en dur : on recompile
    # la méthode avec la nouvelle valeur, dans l'espace de noms de son module.
    for cls in vars(rtrans).values():
        if isinstance(cls, type) and "discover_jump_table_entries" in vars(cls):
            src = inspect.getsource(cls.discover_jump_table_entries)
            if "4 * 256" not in src:
                raise SystemExit("xboxrecomp a changé : plafond des tables introuvable")
            lines = src.replace("4 * 256", f"4 * {cap}").splitlines()
            indent = len(lines[0]) - len(lines[0].lstrip())
            code = "\n".join(l[indent:] for l in lines)
            ns = {}
            exec(compile(code, inspect.getsourcefile(cls), "exec"), vars(rtrans), ns)
            cls.discover_jump_table_entries = ns["discover_jump_table_entries"]
