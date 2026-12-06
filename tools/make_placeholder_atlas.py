#!/usr/bin/env python3
"""
Generates a licence-clean placeholder atlas so a fresh clone builds and runs
without shipping Mojang artwork.

Run tools/build_assets.py with your own client asset pack for the real textures.

    python3 tools/make_placeholder_atlas.py
"""
import os
import struct
import colorsys
import hashlib
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets")
SIZE = 512
TILE = 16
GRID = SIZE // TILE

# The names must match the block registry in app/jni/src/world.c
BLOCKS = """grass_block_top grass_block_side dirt stone cobblestone oak_planks oak_log
oak_log_top oak_leaves sand gravel bedrock water_still lava_still glass bricks
stone_bricks coal_ore iron_ore gold_ore diamond_ore redstone_ore lapis_ore
emerald_ore copper_ore snow ice clay obsidian netherrack soul_sand glowstone
end_stone birch_planks spruce_planks birch_log spruce_log birch_leaves
spruce_leaves sandstone sandstone_top terracotta white_wool orange_wool
magenta_wool yellow_wool lime_wool pink_wool gray_wool light_gray_wool cyan_wool
purple_wool blue_wool brown_wool green_wool red_wool black_wool crafting_table_top
crafting_table_side furnace_front furnace_side furnace_top chest_front chest_side
chest_top bookshelf tnt_side tnt_top melon_side melon_top pumpkin_side pumpkin_top
pumpkin_face hay_block_side hay_block_top farmland dirt_path_top
grass_block_side_overlay short_grass dandelion poppy oak_sapling torch ladder
iron_block gold_block diamond_block emerald_block lapis_block redstone_block
quartz_block_side prismarine sea_lantern magma""".split()

UI_SPRITES = {
    "hotbar": (182, 22), "crosshair": (15, 15), "button": (200, 20),
    "button_highlighted": (200, 20), "button_disabled": (200, 20),
    "slider": (200, 20), "slider_handle": (8, 20),
    "heart_full": (9, 9), "heart_half": (9, 9), "heart_container": (9, 9),
    "food_full": (9, 9), "food_half": (9, 9), "food_container": (9, 9),
    "experience_bar_background": (182, 5), "experience_bar_progress": (182, 5),
    "icon_diamond": (16, 16), "icon_ingot": (16, 16), "icon_dye": (16, 16),
}


def write_atlas(path, entries, width, height, canvas):
    with open(path, "wb") as f:
        f.write(b"AUA1")
        f.write(struct.pack("<III", width, height, len(entries)))
        for name, x, y, w, h in entries:
            b = name.encode()
            f.write(struct.pack("<B", len(b)))
            f.write(b)
            f.write(struct.pack("<HHHH", x, y, w, h))
        f.write(canvas.tobytes())


def color_for(name):
    h = int(hashlib.md5(name.encode()).hexdigest()[:8], 16)
    hue = (h % 360) / 360.0
    sat = 0.35 + ((h >> 9) % 30) / 100.0
    val = 0.45 + ((h >> 17) % 40) / 100.0
    r, g, b = colorsys.hsv_to_rgb(hue, sat, val)
    return (int(r * 255), int(g * 255), int(b * 255), 255)


def build_blocks():
    canvas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    d = ImageDraw.Draw(canvas)
    entries = []
    for i, name in enumerate(BLOCKS[: GRID * GRID]):
        x, y = (i % GRID) * TILE, (i // GRID) * TILE
        base = color_for(name)
        d.rectangle([x, y, x + TILE - 1, y + TILE - 1], fill=base)
        # checker pattern so adjacent blocks read as different faces
        light = tuple(min(255, c + 26) for c in base[:3]) + (255,)
        dark = tuple(max(0, c - 26) for c in base[:3]) + (255,)
        for py in range(4):
            for px in range(4):
                if (px + py) % 2 == 0:
                    d.rectangle([x + px * 4, y + py * 4, x + px * 4 + 3, y + py * 4 + 3], fill=light)
                else:
                    d.rectangle([x + px * 4 + 3, y + py * 4 + 3, x + px * 4 + 3, y + py * 4 + 3], fill=dark)
        d.rectangle([x, y, x + TILE - 1, y + TILE - 1], outline=dark)
        entries.append((name, x, y, TILE, TILE))
    write_atlas(os.path.join(OUT, "atlas.bin"), entries, SIZE, SIZE, canvas)
    print(f"placeholder atlas.bin: {len(entries)} tiles")


def build_ui():
    width = 512
    x = y = shelf = 0
    placed = []
    for name, (w, h) in UI_SPRITES.items():
        if x + w > width:
            x, y, shelf = 0, y + shelf + 2, 0
        placed.append((name, x, y, w, h))
        x += w + 2
        shelf = max(shelf, h)
    height = 1
    while height < y + shelf + 2:
        height *= 2
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    d = ImageDraw.Draw(canvas)
    for name, px, py, w, h in placed:
        if name.startswith("icon_"):
            d.ellipse([px + 1, py + 1, px + w - 2, py + h - 2], fill=(210, 210, 230, 255))
        elif name == "crosshair":
            d.line([px + w // 2, py, px + w // 2, py + h], fill=(255, 255, 255, 220))
            d.line([px, py + h // 2, px + w, py + h // 2], fill=(255, 255, 255, 220))
        elif name.startswith("heart"):
            d.rectangle([px, py, px + w - 1, py + h - 1], fill=(200, 40, 60, 230))
        else:
            d.rectangle([px, py, px + w - 1, py + h - 1], fill=(20, 20, 26, 160))
            d.rectangle([px, py, px + w - 1, py + h - 1], outline=(255, 255, 255, 90))
    write_atlas(os.path.join(OUT, "ui.bin"), placed, width, height, canvas)
    print(f"placeholder ui.bin: {len(placed)} sprites")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    build_blocks()
    build_ui()
