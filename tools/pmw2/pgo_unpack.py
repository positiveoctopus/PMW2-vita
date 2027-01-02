#!/usr/bin/env python3
"""Turns profile.bin of a PGO=gen run into <game>/pgo/*.gcda. usage: pgo_unpack.py <profile.bin> <folder>"""
import pathlib, struct, sys
d, out, at, n = open(sys.argv[1], "rb").read(), pathlib.Path(sys.argv[2]), 0, 0
out.mkdir(parents=True, exist_ok=True)
while at < len(d):
    k, size = struct.unpack_from("<II", d, at); at += 8
    name = pathlib.PurePath(d[at:at + k].decode()).name; at += k
    (out / name).write_bytes(d[at:at + size]); at += size; n += 1
print(n, "files")
