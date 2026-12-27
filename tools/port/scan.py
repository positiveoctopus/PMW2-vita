"""First look at a game: can this project translate it, and what is missing?

Reads a Windows exe (PE), an Xbox executable (XBE) or a PlayStation 2 one (ELF), or a folder that holds one. Prints
a report in Italian and, with --json, writes the facts to a file. Nothing of the game is copied into the output
except names (sections, imported functions, library versions).

usage: python3 -I tools/port/scan.py <exe | folder> [--json report.json]
exit status: 0 candidate, 2 uncertain, 3 not suitable
"""
import argparse
import hashlib
import json
import math
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "research" / "xboxrecomp"))

OK, MAYBE, NO = "candidato", "incerto", "non adatto"
EXIT = {OK: 0, MAYBE: 2, NO: 3}

# Section names and strings left by copy protections and packers.
PROTECT_SECTIONS = {
    "stxt774": "SafeDisc", "stxt371": "SafeDisc", ".sforce": "StarForce", ".sforce3": "StarForce",
    ".cms_t": "SecuROM", ".cms_d": "SecuROM", ".securom": "SecuROM", ".bind": "SteamStub",
    "upx0": "UPX", "upx1": "UPX", ".aspack": "ASPack", ".adata": "ASPack", ".petite": "Petite",
    ".vmp0": "VMProtect", ".vmp1": "VMProtect", ".themida": "Themida",
}
PROTECT_STRINGS = {b"BoG_ *90.0&!!  Yy>": "SafeDisc", b"~~~~~~~~~~~~~~~~~~~~TAGES": "TAGES"}

# DLLs that need a replacement written for each game, and the state of ours.
MIDDLEWARE = {
    "binkw32": "Bink: esempio in runtime/pmw2/host_pmw2_bink.c", "mss32": "Miles Sound System: da scrivere",
    "fmod": "FMOD: da scrivere", "fmodex": "FMOD Ex: da scrivere", "smackw32": "Smacker: da scrivere",
    "openal32": "OpenAL: openal-soft esiste per Vita", "opengl32": "OpenGL: da collegare a vitaGL",
    "ddraw": "DirectDraw: da scrivere", "d3d8": "Direct3D 8: runtime/ref_pes5", "d3d9": "Direct3D 9: runtime/pmw2",
    "vorbisfile": "Ogg Vorbis: libvorbisfile esiste per Vita", "dinput": "DirectInput 5/7: da scrivere",
    "physxloader": "PhysX: da scrivere", "msvbvm60": "Visual Basic 6: non adatto",
}
SYSTEM_DLLS = {"kernel32", "user32", "gdi32", "advapi32", "shell32", "ole32", "oleaut32", "winmm", "ws2_32", "wsock32",
               "comctl32", "comdlg32", "version", "dsound", "dinput8", "imm32", "iphlpapi", "setupapi", "ntdll"}

ENGINES = [
    ("RenderWare", rb"\$Id: //RenderWare/|RenderWare Graphics|rwID_"), ("Unreal Engine", rb"UnrealEngine|Core\.dll\x00.{0,64}Engine\.dll"),
    ("Gamebryo / NetImmerse", rb"NetImmerse|Gamebryo"), ("id Tech", rb"id Software|idTech"),
    ("Havok", rb"Havok|hkpWorld"), ("Lua", rb"Lua 5\.\d|\$Lua: Lua"), ("Bink", rb"Bink Video"), ("Virtools", rb"Virtools"),
    ("CryEngine", rb"CryEngine|CrySystem"), ("Unity", rb"UnityMain|UnityPlayer"),
]


def entropy(b):
    if not b:
        return 0.0
    n = len(b)
    counts = [0] * 256
    for v in b:
        counts[v] += 1
    return -sum(c / n * math.log2(c / n) for c in counts if c)


def runtime_shims(renderer):
    """Names of the Windows functions the runtime implements, read from its tables."""
    names = set()
    files = list((ROOT / "runtime" / "port").glob("*.c"))
    files.append(ROOT / ("runtime/ref_pes5/host_port_d3d8.c" if renderer == "d3d8" else "runtime/pmw2/host_d3d9.c"))
    for f in files:
        for table in re.findall(r"HostShim host_port_\w+_shims\[\w*\]\s*=\s*\{(.*?)\n?\};", f.read_text(encoding="utf-8"), re.S):
            names |= set(re.findall(r"\bE\((\w+)\)", table)) | set(re.findall(r'\{"([^"]+)",', table))
    return names


WS2 = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 51, 52, 57, 101, 103, 108, 111,
       112, 115, 116, 151}
ORDINALS = {"dsound": {1: "DirectSoundCreate", 2: "DirectSoundEnumerateA", 11: "DirectSoundCreate8"}}


def shader_count(data):
    """Direct3D shader blobs: version token ... END token (0x0000FFFF), 4-byte aligned."""
    found = {}
    for kind, hi in (("vs", 0xFFFE), ("ps", 0xFFFF)):
        for m in re.finditer(re.escape(struct.pack("<H", hi)), data):
            at = m.start() - 2
            if at < 0 or at % 4:
                continue
            minor, major = data[at], data[at + 1]
            if major not in (1, 2, 3) or minor > 4:
                continue
            # The next token must be a real instruction, dcl or def; then an END token within 16 KB.
            nxt = struct.unpack_from("<I", data, at + 4)[0] if at + 8 <= len(data) else 0
            if (nxt & 0xFFFF) not in range(0x01, 0x60) and (nxt & 0xFFFF) != 0xFFFE:
                continue
            end = data.find(b"\xff\xff\x00\x00", at + 8, at + 16384)
            if end > 0 and (end - at) % 4 == 0:
                v = f"{kind}_{major}_{minor}"
                found[v] = found.get(v, 0) + 1
    return found


def common_facts(path, data):
    r = {"file": path.name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
    r["engines"] = [n for n, rx in ENGINES if re.search(rx, data, re.S)]
    rw = sorted({m.decode("latin-1") for m in re.findall(rb"\$Id: //RenderWare/([A-Za-z0-9_.]+)/", data)})
    if rw:
        r["renderware_branches"] = rw
        r["renderware_modules"] = len(set(re.findall(rb"\$Id: //RenderWare/[^ ]+/(\w+\.\w+)#", data)))
    return r


def scan_pe(path, data):
    import pefile
    pe = pefile.PE(data=data)
    r = common_facts(path, data)
    no, warn = [], []
    r["type"] = "Windows PE"
    opt = pe.OPTIONAL_HEADER
    if pe.FILE_HEADER.Machine != 0x14C or opt.Magic != 0x10B:
        r["type"] = "Windows PE (non x86 a 32 bit)"
        r["reasons"] = ["il traduttore accetta solo x86 a 32 bit"]
        r["verdict"] = NO
        return r
    r.update(image_base=hex(opt.ImageBase), image_size=opt.SizeOfImage, entry=hex(opt.ImageBase + opt.AddressOfEntryPoint),
             linker=f"{opt.MajorLinkerVersion}.{opt.MinorLinkerVersion}")
    if opt.DATA_DIRECTORY[14].VirtualAddress:
        no.append("programma .NET: non contiene codice x86 da tradurre")
    secs, protections, code = [], set(), 0
    for s in pe.sections:
        name = s.Name.rstrip(b"\0").decode("latin-1")
        raw = s.get_data()
        ent = entropy(raw)
        execu = bool(s.Characteristics & 0x20000020)
        secs.append({"name": name, "va": hex(opt.ImageBase + s.VirtualAddress), "size": s.Misc_VirtualSize,
                     "exec": execu, "entropy": round(ent, 2)})
        if name.lower() in PROTECT_SECTIONS:
            protections.add(PROTECT_SECTIONS[name.lower()])
        if execu:
            code += min(s.Misc_VirtualSize or s.SizeOfRawData, s.SizeOfRawData)
            if ent > 7.2 and s.SizeOfRawData > 0x4000:
                no.append(f"la sezione di codice {name!r} sembra cifrata o compressa (entropia {ent:.2f} su 8)")
    for sig, n in PROTECT_STRINGS.items():
        if sig in data:
            protections.add(n)
    r["sections"], r["code_bytes"], r["protections"] = secs, code, sorted(protections)

    imports = {}
    for e in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
        dll = e.dll.decode("latin-1").lower().removesuffix(".dll")
        for i in e.imports:
            name = i.name.decode("latin-1") if i.name else ORDINALS.get(dll, {}).get(i.ordinal, f"#{i.ordinal}")
            imports.setdefault(dll, []).append(name)
    text = data.lower()
    # Some games load Direct3D by name instead of importing it.
    has = lambda dll: dll in imports or (dll + ".dll").encode() in text
    r["renderer"] = "d3d9" if "d3d9" in imports else "d3d8" if "d3d8" in imports else \
        next((d for d in ("d3d9", "d3d8", "ddraw", "opengl32") if has(d)), None)
    shims = runtime_shims(r["renderer"])
    missing, middleware = {}, {}
    for dll, names in imports.items():
        gone = [n for n in names if n not in shims and not (dll in ("ws2_32", "wsock32") and n[0] == "#" and int(n[1:]) in WS2)]
        if dll in SYSTEM_DLLS or dll in ("d3d8", "d3d9"):
            if gone:
                missing[dll] = sorted(gone)
        else:
            middleware[dll] = {"functions": len(names), "note": MIDDLEWARE.get(dll, "libreria del gioco o di terzi: da esaminare")}
    total = sum(map(len, imports.values()))
    n_missing = sum(map(len, missing.values()))
    r.update(imports=total, missing_imports=missing, middleware=middleware, shaders=shader_count(data))

    minor = []
    if protections and no:
        no.append(f"protezione rilevata: {', '.join(sorted(protections))}. Serve un eseguibile già in chiaro")
    elif protections:
        minor.append(f"resti di protezione ({', '.join(sorted(protections))}), ma il codice sembra in chiaro")
    if r["renderer"] is None:
        warn.append("nessuna API grafica riconosciuta: forse è solo il launcher")
    elif r["renderer"] not in ("d3d8", "d3d9"):
        warn.append(f"grafica {r['renderer']}: il runtime ha solo Direct3D 8 e 9")
    if r["renderer"] == "d3d9" and r["shaders"]:
        warn.append("usa shader Direct3D 9: il renderer attuale disegna solo la pipeline fissa")
    if any(d.startswith("msvcr") or d.startswith("msvcp") for d in imports):
        warn.append("usa la libreria C in una DLL (msvcr*/msvcp*): quelle funzioni sono da scrivere")
    if opt.SizeOfImage > 64 << 20:
        warn.append(f"immagine da {opt.SizeOfImage >> 20} MB: resta poca memoria per i dati")
    if code < 64 << 10 and not no:
        warn.append("pochissimo codice: forse è solo il launcher, il gioco può stare in una DLL")
    if n_missing:
        minor.append(f"{n_missing} funzioni di Windows importate non sono ancora nel runtime")
    r["reasons"] = no + warn + minor
    r["verdict"] = NO if no else MAYBE if warn else OK
    return r


def scan_xbe(path, data):
    from tools.xbe_parser.xbe_parser import XBEParser
    x = XBEParser(str(path)).parse()
    r = common_facts(path, data)
    libs = sorted({f"{l.name.strip()} {l.build}" for l in x.libraries})
    r.update(type="Xbox XBE", title=x.certificate.title_name, libraries=libs, imports=len(x.kernel_imports),
             image_base=hex(x.header.base_address),
             sections=[{"name": s.name, "va": hex(s.virtual_addr), "size": s.virtual_size} for s in x.sections])
    r["reasons"] = [
        "il traduttore x86 legge gli XBE, ma il runtime di questo progetto imita Windows, non il kernel Xbox",
        "Direct3D 8 e DirectSound sono dentro l'eseguibile: vanno trovati e sostituiti funzione per funzione",
        "se esiste la versione PC dello stesso gioco, conviene partire da quella"]
    r["verdict"] = MAYBE
    return r


def scan_ps2(path, data):
    r = common_facts(path, data)
    entry, phoff = struct.unpack_from("<II", data, 24)
    phnum = struct.unpack_from("<H", data, 44)[0]
    segs = [struct.unpack_from("<8I", data, phoff + 32 * i) for i in range(phnum)]
    r.update(type="PlayStation 2 ELF (MIPS R5900)", entry=hex(entry),
             memory=sum(s[5] for s in segs if s[0] == 1), symbols=struct.unpack_from("<I", data, 32)[0] != 0)
    r["reasons"] = [
        "serve un altro traduttore: quello di questo progetto legge solo x86",
        "per PS2 si parte da una decompilazione (come rayman/) o da un traduttore MIPS (ps2recomp, PS2RC-Vita)",
        "se esiste la versione PC dello stesso gioco, conviene partire da quella"]
    r["verdict"] = MAYBE
    return r


def scan(path):
    data = path.read_bytes()
    if data[:2] == b"MZ":
        return scan_pe(path, data)
    if data[:4] == b"XBEH":
        return scan_xbe(path, data)
    if data[:4] == b"\x7fELF" and struct.unpack_from("<H", data, 18)[0] == 8:
        return scan_ps2(path, data)
    r = common_facts(path, data)
    r.update(type="sconosciuto", verdict=NO, reasons=["non è un exe Windows, un XBE né un ELF PS2"])
    return r


def executables(folder):
    """Every game executable of a folder, largest first; installers and tools are left out by name."""
    skip = re.compile(r"unins|setup|install|redist|dxweb|vcredist|config|register", re.I)
    out = []
    for f in folder.rglob("*"):
        if not f.is_file() or skip.search(f.name):
            continue
        if f.suffix.lower() in (".exe", ".xbe", ".elf") or re.fullmatch(r"S[A-Z]{3}_\d{3}\.\d{2}", f.name):
            out.append(f)
    return sorted(out, key=lambda f: -f.stat().st_size)


def show(r):
    mb = lambda n: f"{n / 1048576:.1f} MB"
    print(f"\n{r['file']}  ({r['type']}, {mb(r['size'])})")
    print(f"  Giudizio: {r['verdict'].upper()}")
    for x in r["reasons"]:
        print(f"   - {x}")
    print(f"  SHA-256: {r['sha256']}")
    if "title" in r:
        print(f"  Titolo: {r['title']}")
    if "code_bytes" in r:
        print(f"  Immagine: {mb(r['image_size'])} a {r['image_base']}, codice {mb(r['code_bytes'])}, linker {r['linker']}")
        print(f"  Grafica: {r['renderer'] or '?'}; shader trovati: "
              + (", ".join(f"{k} x{v}" for k, v in sorted(r["shaders"].items())) or "nessuno"))
        gone = sum(map(len, r["missing_imports"].values()))
        print(f"  Funzioni importate: {r['imports']}, di cui di sistema mancanti {gone}")
        for dll, names in sorted(r["missing_imports"].items()):
            print(f"     {dll}: {', '.join(names[:12])}" + (f" (+{len(names) - 12})" if len(names) > 12 else ""))
        for dll, m in sorted(r["middleware"].items()):
            print(f"  Libreria {dll}: {m['functions']} funzioni. {m['note']}")
    if r.get("libraries"):
        print(f"  Librerie XDK: {', '.join(r['libraries'])}")
    if r["engines"]:
        print(f"  Motori e componenti: {', '.join(r['engines'])}")
    if r.get("renderware_branches"):
        print(f"  RenderWare: {', '.join(r['renderware_branches'])}, {r['renderware_modules']} moduli")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("path", type=Path)
    ap.add_argument("--json", type=Path)
    a = ap.parse_args()
    files = executables(a.path) if a.path.is_dir() else [a.path]
    if not files:
        raise SystemExit("nessun eseguibile trovato")
    reports = [scan(f) for f in files]
    for r in reports:
        show(r)
    if a.json:
        a.json.write_text(json.dumps(reports, indent=1, ensure_ascii=False), encoding="utf-8")
    return min(EXIT[r["verdict"]] for r in reports)


if __name__ == "__main__":
    sys.exit(main())
