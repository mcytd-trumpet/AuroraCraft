#!/usr/bin/env python3
"""Generates the launcher icon set (no external assets required)."""
import os
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIZES = {"mipmap-mdpi": 48, "mipmap-hdpi": 72, "mipmap-xhdpi": 96,
         "mipmap-xxhdpi": 144, "mipmap-xxxhdpi": 192}


def make(size):
    s = 4  # supersample
    W = size * s
    im = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    # vertical aurora gradient
    for y in range(W):
        t = y / (W - 1)
        r = int(0x26 + (0x4A - 0x26) * t)
        g = int(0x2A + (0x3B - 0x2A) * t)
        b = int(0x5E + (0x8C - 0x5E) * t)
        d.line([(0, y), (W, y)], fill=(r, g, b, 255))
    # rounded mask
    mask = Image.new("L", (W, W), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, W - 1], radius=W // 5, fill=255)
    # aurora ribbons
    d.polygon([(W * 0.18, W * 0.70), (W * 0.46, W * 0.30), (W * 0.62, W * 0.44),
               (W * 0.40, W * 0.74)], fill=(0x7C, 0x8C, 0xFF, 235))
    d.polygon([(W * 0.36, W * 0.78), (W * 0.58, W * 0.46), (W * 0.74, W * 0.58),
               (W * 0.54, W * 0.80)], fill=(0x4D, 0xD0, 0xE1, 210))
    d.polygon([(W * 0.50, W * 0.40), (W * 0.60, W * 0.62), (W * 0.50, W * 0.55),
               (W * 0.40, W * 0.62)], fill=(255, 255, 255, 240))
    im.putalpha(mask)
    return im.resize((size, size), Image.LANCZOS)


def main():
    for folder, size in SIZES.items():
        out = os.path.join(ROOT, "app", "res", folder)
        os.makedirs(out, exist_ok=True)
        make(size).save(os.path.join(out, "ic_launcher.png"))
        print("icon", folder, size)


if __name__ == "__main__":
    main()
