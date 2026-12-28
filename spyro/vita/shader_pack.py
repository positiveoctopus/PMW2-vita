#!/usr/bin/env python3
"""The shaders a console (or Vita3K with the owner's libshacccg) has already compiled, in one file for the VPK.

    shader_pack.py <folder of vitaGL's cache: .../ux0/data/shader_cache/SPYA00001> [...] <shaders.bin>

They are translations of the game's own programs: for the owner of the copy only, like the VPK, never in the repository.
Format: "SPSH", count, then for each: path ("v/6E/6EBF4FEF3AE0407C.gxp", 32 bytes), size, the bytes (filled up to 4)."""
import re, struct, sys
from pathlib import Path

*folders, out = sys.argv[1:]
found = {}
for folder in folders:
    for p in sorted(Path(folder).rglob('*.gxp')):
        m = re.search(r'(v\d+)/([vf]/[0-9A-F]{2}/[0-9A-F]{1,16}\.gxp)$', p.as_posix())
        if m and p.stat().st_size:
            found[m[1], m[2]] = p.read_bytes()
last = max((k[0] for k in found), key=lambda v: int(v[1:]), default='')
found = {k[1]: b for k, b in found.items() if k[0] == last}      # one version of the cache only
data = b'SPSH' + struct.pack('<I8s', len(found), last.encode())
for name, b in sorted(found.items()):
    data += struct.pack('<32sI', name.encode(), len(b)) + b + bytes(-len(b) % 4)
Path(out).write_bytes(data)
print(f'{len(found)} shader ({last}), {len(data) // 1024} KB')
