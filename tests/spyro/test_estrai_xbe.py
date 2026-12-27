"""python3 -I tests/spyro/test_estrai_xbe.py: reads back small Xbox disc images made here."""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "spyro" / "estrai_xbe.py"


def entry(left, right, sector, size, attr, name):
    e = struct.pack("<HHIIBB", left, right, sector, size, attr, len(name)) + name
    return e + b"\xff" * (-len(e) % 4)


def image(base):
    xbe, other = b"XBEH" + bytes(range(256)) * 20, b"dati" * 700
    a, b = len(entry(0, 0, 0, 0, 0, b"default.xbe")) // 4, len(entry(0, 0, 0, 0, 0, b"media")) // 4
    root = entry(a, a + b, 40, len(xbe), 0x80, b"default.xbe") + entry(0, 0, 34, 2048, 0x10, b"media") + \
        entry(0, 0, 50, 0, 0x80, b"vuoto.txt")
    parts = {32: b"MICROSOFT*XBOX*MEDIA" + struct.pack("<II", 33, 2048), 33: root.ljust(2048, b"\xff"),
             34: entry(0, 0, 60, len(other), 0x80, b"suono.bin").ljust(2048, b"\xff"), 40: xbe, 60: other}
    return {base + s * 2048: d for s, d in parts.items()}, xbe, other


def run(*args):
    return subprocess.run([sys.executable, "-I", str(TOOL), *map(str, args)], capture_output=True, text=True)


with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    for base in (0, 0x18300000):
        parts, xbe, other = image(base)
        with open(t / "a.xiso", "wb") as f:              # sparse: the full disc takes no real space
            for at, d in parts.items():
                f.seek(at)
                f.write(d)
        r = run(t / "a.xiso", t / f"solo{base}")
        assert r.returncode == 2 and "sconosciuta" in r.stdout, r
        assert [p.name for p in (t / f"solo{base}").iterdir()] == ["default.xbe"]
        assert (t / f"solo{base}" / "default.xbe").read_bytes() == xbe
        assert run(t / "a.xiso", t / f"tutto{base}", "--tutto").returncode == 2
        assert (t / f"tutto{base}" / "media" / "suono.bin").read_bytes() == other
        assert (t / f"tutto{base}" / "vuoto.txt").read_bytes() == b""
        (t / "a.xiso").unlink()
    (t / "no.iso").write_bytes(b"x" * 100000)
    assert run(t / "no.iso", t / "no").returncode == 1
print("ok")
