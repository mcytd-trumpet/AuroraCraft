#!/usr/bin/env python3
"""
AuroraCraft asset compiler.

Input : the Minecraft 26.3 asset pack (blocks/items/ui PNGs, supplied by the user),
        plus a handful of generated sprites.
Output: assets/atlas.bin   - 16x16 block texture atlas (nearest sampled)
        assets/ui.bin      - arbitrary rectangle UI atlas (Minecraft GUI art)
        assets/font.bin    - 6x11 monospace glyph atlas for the HUD
        assets/default_skin.bin - RGBA 64x64 default player skin

Binary layout (shared by atlas.bin / ui.bin / font.bin, little endian):
    char   magic[4]   = "AUA1"
    u32    width
    u32    height
    u32    entry_count
    entries[entry_count]:
        u8   name_len
        char name[name_len]
        u16  x, y, w, h
    u8     pixels[width * height * 4]   (RGBA8, row major, top-left origin)

The C renderer (app/jni/src/atlas.c) parses exactly this layout, so no PNG
decoder is needed at runtime on the device.
"""
import os
import sys
import struct
import glob
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_args = [a for a in sys.argv[1:] if not a.startswith("--")]
RAW = os.environ.get("AURORA_ASSETS") or (_args[0] if _args else os.path.join(ROOT, "assets_raw"))
OUT = os.path.join(ROOT, "assets")

BLOCK_ATLAS = 512          # 32x32 tiles of 16px
UI_ATLAS = 1024

# Blocks we want in the first atlas. Everything in blocks/ is included if it
# exists; the list only controls ordering (important: deterministic builds).
PRIORITY_BLOCKS = [
    "grass_block_top", "grass_block_side", "dirt", "stone", "cobblestone",
    "oak_planks", "oak_log", "oak_log_top", "oak_leaves", "sand", "gravel",
    "bedrock", "water_still", "lava_still", "glass", "bricks",
    "stone_bricks", "coal_ore", "iron_ore", "gold_ore", "diamond_ore",
    "redstone_ore", "lapis_ore", "emerald_ore", "copper_ore",
    "snow", "ice", "clay", "mossy_cobblestone", "obsidian",
    "netherrack", "soul_sand", "glowstone", "end_stone",
    "birch_planks", "spruce_planks", "birch_log", "spruce_log",
    "birch_leaves", "spruce_leaves", "sandstone", "sandstone_top",
    "terracotta", "white_wool", "orange_wool", "magenta_wool",
    "yellow_wool", "lime_wool", "pink_wool", "gray_wool",
    "light_gray_wool", "cyan_wool", "purple_wool", "blue_wool",
    "brown_wool", "green_wool", "red_wool", "black_wool",
    "crafting_table_top", "crafting_table_side", "furnace_front",
    "furnace_side", "furnace_top", "chest_front", "chest_side", "chest_top",
    "bookshelf", "tnt_side", "tnt_top", "melon_side", "pumpkin_side",
    "pumpkin_face", "hay_block_side", "farmland", "dirt_path_top",
    "grass_block_side_overlay", "short_grass", "dandelion", "poppy",
    "oak_sapling", "torch", "ladder", "iron_block", "gold_block",
    "diamond_block", "emerald_block", "lapis_block", "redstone_block",
    "quartz_block_side", "prismarine", "sea_lantern", "magma",
]

UI_PRIORITY = [
    "widgets/hotbar.png", "widgets/crosshair.png",
    "widgets/button.png", "widgets/button_highlighted.png",
    "widgets/button_disabled.png",
    "widgets/slider.png", "widgets/slider_handle.png",
    "icons/heart/full.png", "icons/heart/half.png", "icons/heart/container.png",
    "icons/food/full.png", "icons/food/half.png", "icons/food/container.png",
    "hud/experience_bar_background.png", "hud/experience_bar_progress.png",
    "hud/hotbar_attack_indicator_background.png",
    "hud/hotbar_attack_indicator_progress.png",
]


def log(*a):
    print("[assets]", *a, flush=True)


def load_rgba(path):
    im = Image.open(path)
    if im.mode != "RGBA":
        im = im.convert("RGBA")
    return im


def write_atlas(path, entries, width, height, canvas):
    """entries: list of (name, x, y, w, h)"""
    raw = canvas.tobytes()
    assert len(raw) == width * height * 4, (len(raw), width, height)
    with open(path, "wb") as f:
        f.write(b"AUA1")
        f.write(struct.pack("<III", width, height, len(entries)))
        for name, x, y, w, h in entries:
            b = name.encode("utf-8")
            f.write(struct.pack("<B", len(b)))
            f.write(b)
            f.write(struct.pack("<HHHH", x, y, w, h))
        f.write(raw)
    log(f"{path}: {width}x{height}, {len(entries)} entries, {os.path.getsize(path)/1024:.0f} KiB")


def collect_blocks():
    """name -> path for every 16x16 block texture (first match wins)."""
    out = {}
    for p in glob.glob(os.path.join(RAW, "Minecraft_26.3_Blocks_Items/blocks/*/*.png")):
        base = os.path.basename(p)[:-4]
        out.setdefault(base, p)
    return out


def build_block_atlas():
    blocks = collect_blocks()
    order = [n for n in PRIORITY_BLOCKS if n in blocks]
    order += sorted(n for n in blocks if n not in set(order))

    tiles_per_row = BLOCK_ATLAS // 16
    canvas = Image.new("RGBA", (BLOCK_ATLAS, BLOCK_ATLAS), (0, 0, 0, 0))
    entries = []
    idx = 0
    for name in order:
        if idx >= tiles_per_row * tiles_per_row:
            break
        im = load_rgba(blocks[name])
        if im.size != (16, 16):
            im = im.resize((16, 16), Image.NEAREST)
        x = (idx % tiles_per_row) * 16
        y = (idx // tiles_per_row) * 16
        canvas.paste(im, (x, y))
        entries.append((name, x, y, 16, 16))
        idx += 1
    write_atlas(os.path.join(OUT, "atlas.bin"), entries, BLOCK_ATLAS, BLOCK_ATLAS, canvas)
    # name -> tile index table for C side convenience (block registry)
    with open(os.path.join(OUT, "atlas_index.txt"), "w") as f:
        for i, (name, *_rest) in enumerate(entries):
            f.write(f"{name} {i}\n")
    return {name: i for i, (name, *_r) in enumerate(entries)}


def find_ui(rel):
    base = os.path.join(RAW, "Minecraft_26.3_UI_Assets/01_all_ui_assets")
    for cand in (os.path.join(base, rel),
                 os.path.join(base, "03_widgets", os.path.basename(rel)),
                 os.path.join(base, "04_hud", os.path.basename(rel)),
                 os.path.join(base, "05_icons", os.path.basename(rel))):
        if os.path.exists(cand):
            return cand
    hits = glob.glob(os.path.join(base, "**", os.path.basename(rel)), recursive=True)
    return hits[0] if hits else None


def shelf_pack(images, width):
    """images: list of (name, Image). Returns (canvas, entries)."""
    x = y = shelf_h = 0
    placed = []
    for name, im in images:
        w, h = im.size
        if x + w > width:
            x = 0
            y += shelf_h + 2
            shelf_h = 0
        placed.append((name, x, y, w, h))
        x += w + 2
        shelf_h = max(shelf_h, h)
    height = 1
    while height < y + shelf_h + 2:
        height *= 2
    height = max(height, 64)
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    for (name, px, py, w, h), (_n, im) in zip(placed, images):
        canvas.paste(im, (px, py))
    return canvas, placed, height


def build_ui_atlas():
    items = []
    seen = set()
    for rel in UI_PRIORITY:
        p = find_ui(rel)
        if p and p not in seen:
            seen.add(p)
            name = "_".join(rel.split("/")[-2:]) if "/" in rel else rel
            name = os.path.splitext(name)[0]
            if name.startswith("widgets_") or name.startswith("icons_") or name.startswith("hud_"):
                name = name.split("_", 1)[1]
            items.append((name, load_rgba(p)))
    # add every 16x16 icon so future HUD work has material to work with
    base = os.path.join(RAW, "Minecraft_26.3_UI_Assets/00_16x16_only")
    for p in sorted(glob.glob(os.path.join(base, "**", "*.png"), recursive=True)):
        name = "icon_" + os.path.splitext(os.path.basename(p))[0]
        if p in seen or any(n == name for n, _ in items):
            continue
        seen.add(p)
        items.append((name, load_rgba(p)))
    canvas, entries, height = shelf_pack(items, UI_ATLAS)
    write_atlas(os.path.join(OUT, "ui.bin"), entries, UI_ATLAS, height, canvas)
    return {name: (x, y, w, h) for name, x, y, w, h in entries}


FONT_CHARS = "".join(chr(c) for c in range(32, 127))


def build_font():
    # A crisp 5x8 bitmap font drawn from PIL's default font, scaled 1x, white.
    glyphs = []
    for ch in FONT_CHARS:
        im = Image.new("RGBA", (8, 12), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.text((0, 0), ch, fill=(255, 255, 255, 255))
        glyphs.append(("g%02x" % ord(ch), im))
    canvas, entries, height = shelf_pack(glyphs, 256)
    write_atlas(os.path.join(OUT, "font.bin"), entries, 256, height, canvas)


def build_default_skin():
    """A clean 64x64 classic-format skin so the player is never untextured."""
    W = H = 64
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)

    def box(x, y, w, h, color):
        d.rectangle([x, y, x + w - 1, y + h - 1], fill=color)

    def shade(color, f):
        return tuple(max(0, min(255, int(c * f))) for c in color[:3]) + (255,)

    hair = (48, 38, 62)
    skin = (238, 196, 164)
    shirt = (86, 200, 214)
    shirt_dark = (56, 158, 176)
    pants = (52, 58, 82)
    shoe = (34, 34, 44)
    glow = (140, 255, 246)

    # head: base 8x8 at (0,0), face overlay at (8,0)
    box(0, 0, 32, 16, skin)          # clear head region
    box(8, 8, 8, 8, skin)            # face
    box(8, 8, 8, 3, hair)            # fringe
    box(9, 11, 2, 2, glow)           # eyes
    box(13, 11, 2, 2, glow)
    box(10, 14, 4, 1, shade(skin, 0.8))   # mouth
    box(0, 8, 8, 8, hair)            # head right side
    box(16, 8, 8, 8, hair)           # head left side
    box(24, 8, 8, 8, hair)           # head back
    box(0, 0, 32, 8, hair)           # head top strip
    # body 8x12 at (16,16)
    box(16, 16, 24, 12, shirt)
    box(20, 20, 8, 12, shirt)        # front
    box(20, 20, 8, 2, shirt_dark)    # collar
    box(28, 20, 4, 12, shirt_dark)   # back panel
    # arms 4x12 at (40,16) / (32,48)
    for ax in (40, 32):
        for ay in (16, 48):
            box(ax, ay, 16, 12, skin)
    box(44, 20, 4, 12, shirt)        # right arm sleeve
    box(36, 52, 4, 12, shirt)        # left arm sleeve (lower texture region)
    # legs 4x12 at (0,16) / (16,48)
    for lx in (0, 16):
        for ly in (16, 48):
            box(lx, ly, 16, 12, pants)
    box(4, 20, 4, 12, pants)
    box(20, 52, 4, 12, pants)
    box(4, 28, 4, 4, shoe)
    box(20, 60, 4, 4, shoe)
    # thin outline shading for readability in game
    for x, y in ((8, 8),):
        d.rectangle([x, y, x + 7, y + 7], outline=shade(skin, 0.72))
    raw = im.tobytes()
    with open(os.path.join(OUT, "default_skin.bin"), "wb") as f:
        f.write(b"AUSK")
        f.write(struct.pack("<II", W, H))
        f.write(raw)
    log(f"default_skin.bin: {len(raw)} bytes")


def copy_raw_ui():
    """Copy the plain UI art that the native HUD may want later, plus licences."""
    dst = os.path.join(ROOT, "assets", "minecraft_ui")
    os.makedirs(dst, exist_ok=True)
    src = os.path.join(RAW, "Minecraft_26.3_UI_Assets")
    n = 0
    for p in glob.glob(os.path.join(src, "**", "*.png"), recursive=True):
        rel = os.path.relpath(p, src)
        out = os.path.join(dst, rel)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(p, "rb") as fi, open(out, "wb") as fo:
            fo.write(fi.read())
        n += 1
    log(f"copied {n} raw UI pngs -> assets/minecraft_ui")


def main():
    os.makedirs(OUT, exist_ok=True)
    if not os.path.isdir(RAW):
        log("raw asset pack missing at", RAW)
        return 1
    build_block_atlas()
    build_ui_atlas()
    build_font()
    build_default_skin()
    if "--with-raw-ui" in sys.argv:
        copy_raw_ui()
    return 0


if __name__ == "__main__":
    sys.exit(main())
