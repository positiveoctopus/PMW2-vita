#!/usr/bin/env python3
"""The bubble and the LiveArea: our own drawing, nothing of the game's. usage: python3 spyro/vita/art/make.py"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def make(name, w, h, lines):
    image = Image.new("RGB", (w, h))
    draw = ImageDraw.Draw(image)
    for y in range(h):
        k = y / h
        draw.line([(0, y), (w, y)], fill=(int(96 - 60 * k), int(36 - 20 * k), int(150 - 70 * k)))
    draw.ellipse([w * .62, -h * .35, w * 1.15, h * .5], fill=(240, 170, 40))
    y = h * .5
    for text, size in lines:
        font = ImageFont.truetype(FONT, size) if os.path.exists(FONT) else ImageFont.load_default()
        draw.text((w * .07, y), text, font=font, fill=(255, 236, 190))
        y += size * 1.25
    image.quantize(255).save(os.path.join(HERE, name), optimize=True)


make("icon0.png", 128, 128, [("SPYRO", 28), ("prova", 14)])
make("bg.png", 840, 500, [("Spyro: A Hero's Tail", 52), ("build di prova, non ufficiale", 26)])
make("startup.png", 280, 158, [("Avvia", 40)])
