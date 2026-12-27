#!/usr/bin/env python3
"""Ensure no commercial PC game binaries/assets or libshacccg.suprx are bundled in the VPK."""
import sys
import zipfile

FORBIDDEN_EXTS = (".exe", ".dll", ".dat", ".bik", ".ogg", ".suprx", ".mp4")


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: check_vpk_contents.py <pmw2.vpk>", file=sys.stderr)
        return 1
    vpk_path = sys.argv[1]
    bad = []
    with zipfile.ZipFile(vpk_path, "r") as zf:
        names = zf.namelist()
        for n in names:
            lo = n.lower()
            if lo.endswith(FORBIDDEN_EXTS) or "shacccg" in lo:
                bad.append(n)
    if bad:
        print(f"FAIL {vpk_path}: forbidden bundled files: {', '.join(bad)}", file=sys.stderr)
        return 1
    print(f"OK {vpk_path}: clean contents ({len(names)} entries)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
