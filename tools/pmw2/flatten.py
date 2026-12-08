"""Build one translatable image from PMW2.exe + patch.dll (the user's files).

patch.dll, at load time, overwrites 67 places of PMW2.exe with `jmp rel32` to code that lives either in
patch.dll itself or elsewhere in the exe, then (0x10001970) allocates the game's 25 MB memory pool. A static
recompiler only sees the file, so this script does the same patching ahead of time:

- patch.dll's mapped image is relocated to VA 0x1100000 (free space after the exe's last section) and added as
  two sections: .patch (its code) and .patchd (its data and import table);
- each hook site inside .text receives its `jmp`; a hook site outside .text (trampolines in what the image
  otherwise lays out as data) is removed instead by pointing its single caller straight at the destination;
- the patch.dll imports are written to <out>.imports.json for pe_adapter.

An optional modded exe with the same layout (Jackfuste's widescreen fix, from the user's own files) is applied
as a byte diff of its code: --mod PMW2_widescreen.EXE.

usage: flatten.py PMW2.exe patch.dll out.exe xrefs.json [--mod modded.exe]
"""
import json
import struct
import sys

import capstone
import pefile

DLL_VA = 0x1100000
TEXT_LO, TEXT_HI = 0x401000, 0x647000
FALIGN = 0x200


def hooks_of(dll, img, base):
    """(site, dest) pairs from the hook(type, at, to) calls in patch.dll's init."""
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    code = list(md.disasm(img[0x1000:0x5000], base + 0x1000))
    out = []
    for k, i in enumerate(code):
        if i.mnemonic == "call" and i.op_str == hex(base + 0x1060):
            ps = [int(c.op_str, 16) for c in code[max(0, k - 6):k] if c.mnemonic == "push"][-3:]
            typ, at, to = ps[2], ps[1], ps[0]
            assert typ == 0, "only jmp rel32 hooks are handled"
            out.append((at, to))
    return out


def main(exe_path, dll_path, out_path):
    exe = pefile.PE(exe_path)
    dll = pefile.PE(dll_path)
    dbase = dll.OPTIONAL_HEADER.ImageBase
    dimg = bytearray(dll.get_memory_mapped_image())
    hooks = hooks_of(dll, bytes(dimg), dbase)
    # relocate patch.dll to DLL_VA
    delta = (DLL_VA - dbase) & 0xFFFFFFFF
    for blk in dll.DIRECTORY_ENTRY_BASERELOC:
        for e in blk.entries:
            if e.type == 3:
                v, = struct.unpack_from("<I", dimg, e.rva)
                struct.pack_into("<I", dimg, e.rva, (v + delta) & 0xFFFFFFFF)
    reloc = lambda a: a - dbase + DLL_VA if dbase <= a < dbase + 0x100000 else a

    base = exe.OPTIONAL_HEADER.ImageBase
    secs = []  # name, rva, vsize, bytes, characteristics
    for s in exe.sections:
        name = s.Name.rstrip(b"\0").decode()
        data = bytearray(exe.get_memory_mapped_image()[s.VirtualAddress:s.VirtualAddress + max(s.Misc_VirtualSize, s.SizeOfRawData)])
        if name != ".brick":            # .brick is 10 MB of zeros: keep it uninitialised
            data = data[:s.Misc_VirtualSize]
        else:
            data = bytearray()
        secs.append([name, s.VirtualAddress, s.Misc_VirtualSize, data, s.Characteristics])
    sforce = secs[0]

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    img = exe.get_memory_mapped_image()
    report = {"in_text": [], "redirected": []}
    # callers of out-of-.text sites: one linear pass over .text with capstone is unreliable (data in code),
    # so use the disassembler's own cross references
    xrefs = json.load(open(sys.argv[4])) if len(sys.argv) > 4 else []
    callers = {}
    for r in xrefs:
        if r["type"] in ("call", "jump", "cond_jump"):
            callers.setdefault(int(r["to"], 16), []).append(int(r["from"], 16))
    hook_bytes = {a + k for a, _ in hooks for k in range(5)}
    if "--mod" in sys.argv:
        mod = pefile.PE(sys.argv[sys.argv.index("--mod") + 1])
        assert mod.sections[0].Name.rstrip(b"\0") == b".sforce", "the mod must be a patch of this PMW2.exe"
        mimg = mod.get_memory_mapped_image()
        runs, k = [], TEXT_LO - base
        while k < TEXT_HI - base:
            if mimg[k] != img[k]:
                j = k
                while j < TEXT_HI - base and mimg[j] != img[j]:
                    j += 1
                runs.append((k, j))
                k = j
            k += 1
        for a, b in runs:
            clash = hook_bytes & set(range(base + a, base + b))
            assert not clash, f"mod bytes at {base + a:#x} overlap patch.dll hooks"
            off = a - sforce[1]
            sforce[3][off:off + (b - a)] = mimg[a:b]
        report["mod_runs"] = [[hex(base + a), b - a] for a, b in runs]
        print(f"mod: {len(runs)} byte runs, {sum(b - a for a, b in runs)} bytes applied")
    # x87 alias encodings the disassembler cannot decode, on the code path: replaced by NOPs.
    # 0x4A5690 "dc d0" (FCOM ST(0), undocumented alias) right after a call: its status flags are overwritten by
    # the fcomp/fnstsw pair a few instructions later, so the NOPs change nothing the game can see.
    for at, old in ((0x4A5690, b"\xdc\xd0"),):
        off = at - base - sforce[1]
        assert bytes(sforce[3][off:off + len(old)]) == old, f"unexpected bytes at {at:#x}"
        sforce[3][off:off + len(old)] = b"\x90" * len(old)
    report["x87_alias_nops"] = ["0x4A5690"]
    for at, to in hooks:
        to = reloc(to)
        if TEXT_LO <= at < TEXT_HI:
            off = at - base - sforce[1]
            sforce[3][off:off + 5] = b"\xe9" + struct.pack("<i", to - (at + 5))
            report["in_text"].append([hex(at), hex(to)])
            continue
        frm = callers.get(at, [])
        assert len(frm) == 1, f"site {at:#x} has callers {frm}"
        f = frm[0]
        ins = next(md.disasm(img[f - base:f - base + 16], f))
        b = ins.bytes
        if b[0] in (0xE8, 0xE9):
            p = 1
        elif b[0] == 0x0F and 0x80 <= b[1] <= 0x8F:
            p = 2
        else:
            raise SystemExit(f"caller {f:#x} of {at:#x} is not a rel32 branch: {ins.mnemonic} {ins.op_str}")
        off = f - base - sforce[1] + p
        sforce[3][off:off + 4] = struct.pack("<i", to - (f + ins.size))
        report["redirected"].append([hex(f), ins.mnemonic, hex(at), hex(to)])

    # patch.dll sections: code at DLL_VA+0x1000 (size 0x4000), data after
    secs.append([".patch", DLL_VA - base + 0x1000, 0x4000, dimg[0x1000:0x5000], 0x60000020])
    secs.append([".patchd", DLL_VA - base + 0x5000, len(dimg) - 0x5000, dimg[0x5000:], 0xC0000040])

    secs.sort(key=lambda t: t[1])
    for a, b in zip(secs, secs[1:]):
        assert a[1] + a[2] <= b[1], f"{a[0]} overlaps {b[0]}"
    # write a fresh PE: original headers, new section table
    hdr = bytearray(exe.get_memory_mapped_image()[:exe.OPTIONAL_HEADER.SizeOfHeaders])
    hdr += b"\0" * (0x400 - len(hdr))   # room for 7 section headers (sections start at RVA 0x1000)
    pe_off = exe.DOS_HEADER.e_lfanew
    nsec_off = pe_off + 6
    opt_off = pe_off + 24
    sec_off = opt_off + exe.FILE_HEADER.SizeOfOptionalHeader
    assert sec_off + 40 * len(secs) <= len(hdr)
    struct.pack_into("<H", hdr, nsec_off, len(secs))
    struct.pack_into("<I", hdr, opt_off + 60, len(hdr))  # SizeOfHeaders
    raw = len(hdr)
    blobs = []
    for k, (name, rva, vsz, data, ch) in enumerate(secs):
        rsz = (len(data) + FALIGN - 1) // FALIGN * FALIGN
        struct.pack_into("<8sIIIIIIHHI", hdr, sec_off + 40 * k, name.encode(), vsz, rva, rsz,
                         raw if rsz else 0, 0, 0, 0, 0, ch)
        blobs.append(bytes(data) + b"\0" * (rsz - len(data)))
        raw += rsz
    last = secs[-1]
    struct.pack_into("<I", hdr, opt_off + 56, (last[1] + last[2] + 0xFFF) & ~0xFFF)  # SizeOfImage
    with open(out_path, "wb") as f:
        f.write(hdr)
        for b in blobs:
            f.write(b)

    # patch.dll's imports, at their relocated IAT slots
    imps = []
    for e in dll.DIRECTORY_ENTRY_IMPORT:
        d = e.dll.decode().lower().removesuffix(".dll")
        for i in e.imports:
            imps.append({"dll": d, "function": i.name.decode(), "thunk_addr": hex(reloc(i.address))})
    json.dump(imps, open(out_path + ".imports.json", "w"), indent=1)
    report["dll_init"] = hex(reloc(dbase + 0x1970))
    report["hooks"] = len(hooks)
    json.dump(report, open(out_path + ".flatten.json", "w"), indent=1)
    print(f"{len(hooks)} hooks: {len(report['in_text'])} written in .text, {len(report['redirected'])} callers redirected;"
          f" patch.dll at {DLL_VA:#x}, init {report['dll_init']}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
