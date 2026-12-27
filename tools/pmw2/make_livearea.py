#!/usr/bin/env python3
"""LiveArea images for the .vpk from SteamGridDB artwork of Pac-Man World 2 (game 38155).

usage: make_livearea.py <sce_sys> [cache folder]

The artwork is downloaded when the package is built and never committed. Credits (SteamGridDB users):
  background  hero 145764 by Meepmeep189      https://www.steamgriddb.com/hero/145764
  logo        logo 35605 by Tarrmantis        https://www.steamgriddb.com/logo/35605
  icon        icon 80627 by cRVD12            https://www.steamgriddb.com/icon/80627
"""
import hashlib
import os
import subprocess
import sys

from PIL import Image, ImageFilter

CDN = "https://cdn2.steamgriddb.com/"
ART = {
    "hero": ("hero/694edb224358e8c2a4d16b7995d2d972.png", "1ae352e590a1837655d72d59e8b73be2dd09b082e27879478de592a1c823737b"),
    "logo": ("logo/3d015642567b62204c8bce00b2b1d60c.png", "d8ece5dc9611163ce75d0111e4ff8497211d2bc393dd7da5493cd4354df34a39"),
    "icon": ("icon/ef787dffe53627045b60ebd58188fa30.png", "718e1842560b029508b3380ad1dd9810b811757421e3cb0d1bb8094164fd5188"),
}
TEMPLATE = """<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
</livearea>
"""


def fetch(name, cache):
    path, sha = ART[name]
    f = os.path.join(cache, os.path.basename(path))
    if not os.path.isfile(f):
        subprocess.run(["curl", "-sSfL", "-A", "Mozilla/5.0", "-o", f + ".part", CDN + path], check=True)
        os.replace(f + ".part", f)
    got = hashlib.sha256(open(f, "rb").read()).hexdigest()
    if got != sha:
        os.remove(f)
        raise SystemExit("%s: unexpected content (SHA-256 %s)" % (path, got))
    return Image.open(f).convert("RGBA")


def with_logo(im, logo, width, at):
    """The logo at `width` pixels, top left corner `at`, over a soft shadow."""
    small = logo.resize((width, round(logo.height * width / logo.width)), Image.LANCZOS)
    layer = Image.new("RGBA", im.size)
    layer.paste(small, at)
    shadow = Image.new("RGBA", im.size, (0, 0, 0, 0))
    shadow.putalpha(layer.getchannel("A").filter(ImageFilter.GaussianBlur(6)).point(lambda v: v * 7 // 10))
    return Image.alpha_composite(Image.alpha_composite(im, shadow), layer)


def save(im, path):
    """8-bit palette PNG, the only kind the Vita accepts here."""
    im.convert("RGB").quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG).save(path, optimize=True)


def main():
    out = sys.argv[1]
    cache = sys.argv[2] if len(sys.argv) > 2 else "work/livearea"
    contents = os.path.join(out, "livearea", "contents")
    os.makedirs(contents, exist_ok=True)
    os.makedirs(cache, exist_ok=True)
    hero, logo, icon = (fetch(n, cache) for n in ("hero", "logo", "icon"))
    logo = logo.crop(logo.getchannel("A").getbbox())

    # Background 840x500: the start button covers (280,139)-(560,297), so Pac-Man stands right of it, the logo above.
    x = 345
    bg = hero.crop((x, 0, x + 1042, 620)).resize((840, 500), Image.LANCZOS)
    save(with_logo(bg, logo, 300, (270, 14)), os.path.join(contents, "bg.png"))

    # Start button 280x158: Pac-Man's half of the artwork with the logo.
    st = hero.crop((440, 28, 1440, 592)).resize((280, 158), Image.LANCZOS)
    save(with_logo(st, logo, 136, (8, 12)), os.path.join(contents, "startup.png"))

    # Icon 128x128: the console shows it as a round bubble; the corners are filled in all the same.
    ic = icon.crop(icon.getchannel("A").getbbox()).resize((128, 128), Image.LANCZOS)
    save(Image.alpha_composite(Image.new("RGBA", (128, 128), (16, 24, 48, 255)), ic), os.path.join(out, "icon0.png"))
    with open(os.path.join(contents, "template.xml"), "w", encoding="utf-8") as f:
        f.write(TEMPLATE)
    print("LiveArea images from SteamGridDB in " + out)


if __name__ == "__main__":
    main()
