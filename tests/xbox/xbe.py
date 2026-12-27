"""Wraps the PE built from demo.c in an XBE (our own code only; no signature, so no console would run it).

usage: python3 -I tests/xbox/xbe.py <demo.pe> <default.xbe>
"""
import struct
import sys
import pefile

BASE = 0x10000
# DbgPrint, MmAllocateContiguousMemory, MmGetPhysicalAddress, NtCreateFile, NtReadFile, NtClose,
# PsCreateSystemThreadEx, KeDelayExecutionThread, HalReturnToFirmware: the order of the enum in demo.c
ORDINALS = [8, 165, 173, 190, 219, 187, 255, 99, 49]


def main(src, dst):
    pe = pefile.PE(src)
    base = pe.OPTIONAL_HEADER.ImageBase
    assert base == 0x20000, hex(base)
    sym = {}
    strtab = pe.FILE_HEADER.PointerToSymbolTable + pe.FILE_HEADER.NumberOfSymbols * 18
    raw = pe.__data__
    i = 0
    while i < pe.FILE_HEADER.NumberOfSymbols:
        o = pe.FILE_HEADER.PointerToSymbolTable + i * 18
        name, value, sec, _, _, aux = struct.unpack_from("<8sIhHBB", raw, o)
        if name[:4] == bytes(4):
            s = strtab + struct.unpack_from("<I", name, 4)[0]
            name = bytes(raw[s:raw.find(b"\0", s)])
        name = name.rstrip(b"\0").decode("latin-1")
        if sec > 0:
            sym[name] = base + pe.sections[sec - 1].VirtualAddress + value
        i += 1 + aux
    head = bytearray(0x1000)
    names, secs, out, at = 0x600, 0x400, bytearray(), 0x1000
    cert, lib = 0x200, 0x800
    n = 0
    for s in pe.sections:
        name = s.Name.rstrip(b"\0")
        if name not in (b".text", b".rdata", b".data", b".bss"):
            continue
        va, vs, data = base + s.VirtualAddress, s.Misc_VirtualSize, bytearray(s.get_data()[:s.Misc_VirtualSize])
        if name == b".bss":
            data = bytearray()
        if va <= sym["_thunks"] < va + vs:
            struct.pack_into(f"<{len(ORDINALS) + 1}I", data, sym["_thunks"] - va, *(o | 0x80000000 for o in ORDINALS), 0)
        flags = 2 | (4 if name == b".text" else 1 if name in (b".data", b".bss") else 0)
        struct.pack_into("<7I", head, secs + n * 56, flags, va, vs, at if data else 0, len(data), BASE + names, 0)
        struct.pack_into("<2I", head, secs + n * 56 + 28, BASE + 0xF00, BASE + 0xF02)
        head[names:names + len(name)] = name
        names += 16
        data += bytes(-len(data) % 0x1000)
        out += data
        at += len(data)
        n += 1
    end = max(base + s.VirtualAddress + s.Misc_VirtualSize for s in pe.sections)
    head[0:4] = b"XBEH"
    struct.pack_into("<I", head, 0x104, BASE)
    struct.pack_into("<7I", head, 0x108, 0x1000, end - BASE, 0x178, 0, BASE + cert, n, BASE + secs)
    struct.pack_into("<2I", head, 0x124, 0, base + pe.OPTIONAL_HEADER.AddressOfEntryPoint ^ 0xA8FC57AB)
    struct.pack_into("<4I", head, 0x130, 0x10000, 0x100000, 0x1000, base)          # stack, heap reserve/commit, PE base
    struct.pack_into("<I", head, 0x158, sym["_thunks"] ^ 0x5B6D40B6)
    struct.pack_into("<2I", head, 0x160, 1, BASE + lib)
    struct.pack_into("<3I", head, cert, 0x1D0, 0, 0xFFFF0001)
    title = "Demo Xbox".encode("utf-16-le")
    head[cert + 12:cert + 12 + len(title)] = title
    struct.pack_into("<8s4H", head, lib, b"DEMOLIB\0", 1, 0, 5849, 0)
    open(dst, "wb").write(head + out)


main(*sys.argv[1:])
