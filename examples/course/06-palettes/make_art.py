"""Makes the art of course example 06 (site/onboarding/colour.md). Run once from this folder with
any Python 3: `py make_art.py`. The results are committed, so a build doesn't need it.

  art/creature.png               16x16, 9 colours: a 16-colour sprite
  art/creature_glow.png          the same picture; its import settings make the belly's colours cycle
  art/creature_glow.import.json  the cycle

The two images have the same colours, but the cycle makes their palettes different, so they take a
palette slot each.

Plain Python (zlib), no imaging library.
"""

import json
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))

# The creature as palette entries (0 transparent); entries 4, 8 and 9 are the belly's stripes.
ROWS = [
    ".......77.......",
    "........1.......",
    ".....111111.....",
    "....12222221....",
    "...1222222221...",
    "..122552255221..",
    "..122562256221..",
    "..122222222221..",
    "..123222222321..",
    "..12234894893221",
    "...123894894321.",
    "...1233333321...",
    "....11333311....",
    "....131..131....",
    "...1331..1331...",
    "...1111..1111...",
]
# Colours in steps of 8, one DS level, so no two of them round to the same DS colour.
COLOURS = {
    "1": (24, 16, 48), "2": (64, 160, 72), "3": (40, 104, 56), "4": (176, 224, 120),
    "5": (240, 240, 240), "6": (16, 16, 24), "7": (248, 208, 64), "8": (224, 248, 160),
    "9": (120, 192, 80),
}
BELLY_CYCLE = ["4", "8", "9"]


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


def hex_colour(rgb):
    return "#%02x%02x%02x" % rgb


def main():
    pixels = []
    for row in ROWS:
        for c in row:
            pixels.append((0, 0, 0, 0) if c == "." else COLOURS[c] + (255,))
    write_png(os.path.join(HERE, "art", "creature.png"), 16, 16, pixels)
    write_png(os.path.join(HERE, "art", "creature_glow.png"), 16, 16, pixels)
    settings = {"cycles": [{"colors": [hex_colour(COLOURS[c]) for c in BELLY_CYCLE], "fps": 8}]}
    with open(os.path.join(HERE, "art", "creature_glow.import.json"), "w", newline="\n") as f:
        json.dump(settings, f)
        f.write("\n")


if __name__ == "__main__":
    main()
