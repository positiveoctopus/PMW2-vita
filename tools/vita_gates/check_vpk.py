#!/usr/bin/env python3
"""Validate PS Vita VPK structure, param.sfo ATTRIBUTE2, eboot.bin FSELF, and PNG-8 LiveArea."""
import re
import struct
import sys
import zipfile


def parse_sfo(data: bytes) -> dict:
    magic, _ver, key_off, data_off, count = struct.unpack_from("<4sIIII", data, 0)
    if magic != b"\x00PSF":
        raise ValueError("invalid param.sfo magic")
    out = {}
    for i in range(count):
        k_off, fmt, length, _max_len, d_off = struct.unpack_from("<HHIII", data, 20 + i * 16)
        k_end = data.index(b"\x00", key_off + k_off)
        key = data[key_off + k_off : k_end].decode("ascii", "replace")
        raw = data[data_off + d_off : data_off + d_off + length]
        if fmt == 0x0404:
            out[key] = struct.unpack_from("<I", raw, 0)[0]
        else:
            out[key] = raw.rstrip(b"\x00").decode("utf-8", "replace")
    return out


def check_png8(data: bytes, expected_w: int, expected_h: int) -> list[str]:
    errs = []
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        return ["not a valid PNG file"]
    w, h, bit_depth, color_type = struct.unpack_from(">IIBB", data, 16)
    if (w, h) != (expected_w, expected_h):
        errs.append(f"dimensions {w}x{h} != {expected_w}x{expected_h}")
    if bit_depth != 8 or color_type != 3:
        errs.append(f"not 8-bit indexed PNG (bit_depth={bit_depth}, color_type={color_type})")
    return errs


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: check_vpk.py <pmw2.vpk>", file=sys.stderr)
        return 1
    vpk_path = sys.argv[1]
    errors, warnings = 0, 0
    with zipfile.ZipFile(vpk_path, "r") as zf:
        names = zf.namelist()
        required = [
            "eboot.bin",
            "sce_sys/param.sfo",
            "sce_sys/icon0.png",
            "sce_sys/livearea/contents/bg.png",
            "sce_sys/livearea/contents/startup.png",
            "sce_sys/livearea/contents/template.xml",
        ]
        for req in required:
            if req not in names:
                print(f"ERROR: missing {req}")
                errors += 1

        if "eboot.bin" in names:
            eb = zf.read("eboot.bin")
            if not eb.startswith(b"SCE\x00"):
                print("ERROR: eboot.bin does not have SCE\\0 FSELF magic")
                errors += 1

        if "sce_sys/param.sfo" in names:
            sfo = parse_sfo(zf.read("sce_sys/param.sfo"))
            attr2 = sfo.get("ATTRIBUTE2", 0)
            if (attr2 & 0xC) == 0xC:
                print(f"info: ATTRIBUTE2=0x{attr2:X} (+109 MiB main memory)")
            else:
                print(f"ERROR: ATTRIBUTE2=0x{attr2:X} does not enable +109 MiB main memory (need 0xC)")
                errors += 1
            tid = sfo.get("TITLE_ID", "")
            print(f"info: TITLE_ID={tid} APP_VER={sfo.get('APP_VER','')} TITLE='{sfo.get('TITLE','')}' CATEGORY='{sfo.get('CATEGORY','')}'")
            if not re.match(r"^[A-Z]{4}[0-9]{5}$", tid):
                print(f"WARN:  TITLE_ID '{tid}' is not 4 uppercase letters + 5 digits")
                warnings += 1

        for path, (ew, eh) in [
            ("sce_sys/icon0.png", (128, 128)),
            ("sce_sys/livearea/contents/bg.png", (840, 500)),
            ("sce_sys/livearea/contents/startup.png", (280, 158)),
        ]:
            if path in names:
                for e in check_png8(zf.read(path), ew, eh):
                    print(f"ERROR: {path}: {e}")
                    errors += 1

        print(f"{len(names)} entries; {errors} error(s), {warnings} warning(s)")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
