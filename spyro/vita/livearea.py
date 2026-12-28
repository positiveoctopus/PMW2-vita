#!/usr/bin/env python3
"""The bubble and the LiveArea from SteamGridDB artwork of Spyro: A Hero's Tail (game 34875).

usage: python3 -I spyro/vita/livearea.py <output folder> [cache folder]

The artwork is downloaded when the package is built and never committed. Credits (SteamGridDB users):
  background    hero 7467 by Benuno            https://www.steamgriddb.com/hero/7467
  start button  hero 124221 by AnimeFan69      https://www.steamgriddb.com/hero/124221
  logo          logo 8448 by lontanadascienza   https://www.steamgriddb.com/logo/8448
  icon          icon 16991 by Kynd             https://www.steamgriddb.com/icon/16991
"""
import hashlib
import os
import subprocess
import sys

from PIL import Image, ImageFilter

CDN = "https://cdn2.steamgriddb.com/"
ART = {
    "bg": ("hero/78aa9cdf7ccc43360c7b8d362a07d223.png", "e153244f2ce3cc9dd333ef24e636bc28df9e5d5466367f9ccee3aa4b835ec817"),
    "start": ("hero/df14fef9b9ba8b71a3dc80e50576a617.jpg", "4df5c066e2642eabc2ac6da84f685ded133344aac51df6ac8ab0088690cdec4f"),
    "logo": ("logo/44590aa922914066f965ae67be0222d2.png", "c1de14ebe224c547a72f80579436e904d3e8481464eeef77e4bc5586225b4877"),
    "icon": ("icon/84c4f0b0bf96a0cd9082433e88811703.ico", "71077659e50c333257371e60acf7696ac5ed8cd4d09da7be862f0419a94cd856"),
}


def fetch(name, cache):
    path, sha = ART[name]
    f = os.path.join(cache, os.path.basename(path))
    if not os.path.isfile(f):
        subprocess.run(["curl", "-sSfL", "-o", f + ".part", CDN + path], check=True)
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
    os.makedirs(out, exist_ok=True)
    os.makedirs(cache, exist_ok=True)
    bg, start, logo, icon = (fetch(n, cache) for n in ("bg", "start", "logo", "icon"))
    logo = logo.crop(logo.getchannel("A").getbbox())
    # Background 840x500: the start button covers (280,139)-(560,297); the logo stands on its left
    k = bg.height / 620
    back = bg.crop((round(BGX * k), 0, round((BGX + 1042) * k), bg.height)).resize((840, 500), Image.LANCZOS)
    save(with_logo(back, logo, 250, (16, 14)), os.path.join(out, "bg.png"))
    # Start button 280x158: the characters
    k = start.height / 620
    save(start.crop(tuple(round(v * k) for v in (STX, 40, STX + 1028, 620))).resize((280, 158), Image.LANCZOS), os.path.join(out, "startup.png"))
    # Icon 128x128: the console shows it as a round bubble
    icon = icon.resize((128, 128), Image.LANCZOS)
    save(Image.alpha_composite(Image.new("RGBA", (128, 128), (70, 30, 110, 255)), icon), os.path.join(out, "icon0.png"))
    print("LiveArea from SteamGridDB in " + out)


BGX, STX = 0, 760      # where the crops begin, for artwork 620 lines high
if __name__ == "__main__":
    main()
