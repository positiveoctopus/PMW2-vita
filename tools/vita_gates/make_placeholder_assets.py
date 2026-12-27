#!/usr/bin/env python3
"""Generate PS Vita LiveArea-compliant 8-bit indexed PNG assets and template.xml."""
import os
import struct
import sys
import zlib


def write_png8(path: str, width: int, height: int, palette_rgb: list[tuple[int, int, int]], pixels: bytes) -> None:
    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)  # 8-bit indexed
    plte = b"".join(struct.pack("BBB", r, g, b) for (r, g, b) in palette_rgb)
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw.extend(pixels[y * width : (y + 1) * width])
    idat = zlib.compress(bytes(raw), level=9)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"PLTE", plte) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def make_gradient_card(width: int, height: int, accent_idx: int) -> bytes:
    buf = bytearray(width * height)
    cx, cy = width // 2, height // 2
    r_outer = min(width, height) // 3
    for y in range(height):
        bg = 0 if y < height // 2 else 1
        row_off = y * width
        for x in range(width):
            if x < 6 or x >= width - 6 or y < 6 or y >= height - 6:
                buf[row_off + x] = 2
            else:
                dx, dy = x - cx, y - cy
                if dx * dx + dy * dy <= r_outer * r_outer and not (dx > 0 and abs(dy) * 2 < dx):
                    buf[row_off + x] = accent_idx
                else:
                    buf[row_off + x] = bg
    return bytes(buf)


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: make_placeholder_assets.py <sce_sys_dir>", file=sys.stderr)
        return 1
    out = sys.argv[1]
    palette = [
        (16, 24, 48),   # 0: deep navy
        (10, 14, 30),   # 1: darker navy
        (250, 204, 21), # 2: pacman gold border/emblem
        (255, 224, 64), # 3: bright yellow
    ]
    write_png8(os.path.join(out, "icon0.png"), 128, 128, palette, make_gradient_card(128, 128, 2))
    write_png8(os.path.join(out, "livearea", "contents", "bg.png"), 840, 500, palette, make_gradient_card(840, 500, 3))
    write_png8(os.path.join(out, "livearea", "contents", "startup.png"), 280, 158, palette, make_gradient_card(280, 158, 2))

    tpl_path = os.path.join(out, "livearea", "contents", "template.xml")
    os.makedirs(os.path.dirname(tpl_path), exist_ok=True)
    with open(tpl_path, "w", encoding="utf-8") as f:
        f.write(
            '<?xml version="1.0" encoding="utf-8"?>\n'
            '<livearea style="a1" format-ver="01.00" content-rev="1">\n'
            '  <livearea-background>\n'
            '    <image>bg.png</image>\n'
            '  </livearea-background>\n'
            '  <gate>\n'
            '    <startup-image>startup.png</startup-image>\n'
            '  </gate>\n'
            '</livearea>\n'
        )
    print(f"generated LiveArea PNG-8 assets in {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
