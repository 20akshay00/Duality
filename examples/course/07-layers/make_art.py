"""Makes the art of course example 07 (site/onboarding/layers.md). Run once from this folder with
any Python 3: `py make_art.py`. The results are committed, so a build doesn't need it.

  art/backgrounds/garden.png   256 x 192, the Back layer: grass, a tree trunk, a river along the bottom
  art/backgrounds/treetop.png  96 x 96, the Front layer: the tree's crown, transparent around it
  art/walker.png               16 x 16, the character
  art/ghost.png                16 x 16
  art/coin.png                 8 x 8
  art/lamp.png                 8 x 8, a lantern standing on the ground

Colours are in steps of 8 (one DS level each), and the grass and the water repeat every 16 pixels,
so the garden needs few distinct tiles.

Plain Python (zlib), no imaging library.
"""

import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))

# Where things are in the garden (the scene file places the treetop to match).
TRUNK_X, TRUNK_W, TRUNK_TOP, TRUNK_FOOT = 90, 16, 56, 100
RIVER = 164
CROWN = (48, 44, 34)  # centre x, y and radius in treetop.png


def write_png(path, width, height, pixels):
    """pixels: width * height (r, g, b, a) tuples, row by row."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter: none
        for x in range(width):
            raw.extend(pixels[y * width + x])

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def from_rows(rows, colours):
    """Pixel art from strings: '.' is transparent, other characters name colours."""
    pixels = []
    for row in rows:
        for c in row:
            pixels.append((0, 0, 0, 0) if c == "." else colours[c] + (255,))
    return len(rows[0]), len(rows), pixels


def make_garden():
    w, h = 256, 192
    pixels = []
    for y in range(h):
        for x in range(w):
            if y >= RIVER:  # water: streaks that repeat every 16 pixels
                c = (96, 176, 248) if (y - RIVER) % 8 == 0 and (x + (y - RIVER) * 2) % 16 < 6 else (32, 96, 200)
            elif TRUNK_X <= x < TRUNK_X + TRUNK_W and TRUNK_TOP <= y < TRUNK_FOOT:
                edge = x - TRUNK_X in (0, 1, TRUNK_W - 2, TRUNK_W - 1)
                c = (88, 48, 24) if edge else ((128, 72, 32) if (y // 4) % 3 else (112, 64, 32))
            elif y >= RIVER - 4:  # the bank
                c = (152, 128, 80)
            else:  # grass: a 16-pixel pattern
                c = (72, 152, 64) if (x % 16, y % 16) in ((3, 5), (11, 13), (7, 1)) else (56, 136, 56)
            pixels.append(c + (255,))
    write_png(os.path.join(HERE, "art", "backgrounds", "garden.png"), w, h, pixels)


def make_treetop():
    size = 96
    cx, cy, r = CROWN
    pixels = []
    for y in range(size):
        for x in range(size):
            d = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
            if d >= r:
                pixels.append((0, 0, 0, 0))
            elif d >= r - 2:
                pixels.append((24, 80, 32, 255))
            else:
                leaf = (x * 7 + y * 13) % 11 == 0
                light = x + y < cx + cy - 20 and (x + 2 * y) % 5 == 0
                c = (96, 184, 72) if light else (40, 112, 40) if leaf else (48, 128, 48)
                pixels.append(c + (255,))
    write_png(os.path.join(HERE, "art", "backgrounds", "treetop.png"), size, size, pixels)


WALKER = [
    "....1111........",
    "...122221.......",
    "...122221.......",
    "...133331.......",
    "....1331........",
    "..11444411......",
    ".1444444441.....",
    ".1414444141.....",
    ".1414444141.....",
    ".1314444131.....",
    "...144441.......",
    "...155551.......",
    "...151151.......",
    "...151151.......",
    "...151151.......",
    "...11..11.......",
]
WALKER = [row[:12].rjust(14, ".").ljust(16, ".") for row in WALKER]  # centred in 16
WALKER_COLOURS = {"1": (32, 32, 64), "2": (176, 112, 48), "3": (232, 176, 136), "4": (48, 96, 224), "5": (64, 64, 96)}

GHOST = [
    ".....111111.....",
    "...1122222211...",
    "..122222222221..",
    ".12222222222221.",
    ".12233222233221.",
    "1222332222332221",
    "1222222222222221",
    "1222222442222221",
    "1222222442222221",
    "1222222222222221",
    "1222222222222221",
    "1222222222222221",
    "1222222222222221",
    "1221222112221221",
    "121.1221..1221.1",
    "1....11....11...",
]
GHOST_COLOURS = {"1": (160, 176, 224), "2": (232, 240, 248), "3": (32, 32, 80), "4": (64, 48, 112)}

COIN = [
    "..1111..",
    ".122221.",
    "12233221",
    "12322321",
    "12322321",
    "12233221",
    ".122221.",
    "..1111..",
]
COIN_COLOURS = {"1": (128, 72, 8), "2": (248, 192, 40), "3": (248, 240, 144)}

LAMP = [
    "...11...",
    "..1221..",
    ".123321.",
    ".133331.",
    ".123321.",
    "..1111..",
    "...44...",
    "..4444..",
]
LAMP_COLOURS = {"1": (80, 48, 16), "2": (248, 176, 48), "3": (248, 248, 160), "4": (64, 64, 72)}


def main():
    make_garden()
    make_treetop()
    for name, rows, colours in (("walker", WALKER, WALKER_COLOURS), ("ghost", GHOST, GHOST_COLOURS),
                                ("coin", COIN, COIN_COLOURS), ("lamp", LAMP, LAMP_COLOURS)):
        w, h, pixels = from_rows(rows, colours)
        write_png(os.path.join(HERE, "art", name + ".png"), w, h, pixels)


if __name__ == "__main__":
    main()
