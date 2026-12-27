"""Writes the crates' art into art/crates/ (python make_art.py; no packages needed).

Both are 16x16 sprites. A game that copies them owns the files: redraw them in any editor.
"""
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art", "crates")


def write_png(name, width, height, pixel):
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(pixel(x, y))
    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")
    path = os.path.join(ART, name + ".png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print("wrote art/crates/%s.png (%dx%d)" % (name, width, height))


def rgb(r, g, b):
    return (r, g, b, 255)


INK = rgb(44, 24, 16)
EDGE_LIGHT, EDGE = rgb(226, 170, 98), rgb(190, 128, 66)      # the crate's frame, lit from the top left
PLANK_LIGHT, PLANK, GAP = rgb(170, 108, 56), rgb(146, 88, 46), rgb(92, 52, 30)
STONE_INK = rgb(30, 34, 48)
STONE_LIGHT, STONE, STONE_DARK = rgb(176, 186, 204), rgb(130, 140, 164), rgb(88, 96, 122)


def crate(x, y):
    """Three planks in a frame, with a brace from corner to corner and a nail in each corner."""
    if x in (0, 15) or y in (0, 15):
        return INK
    if (x in (2, 13)) and (y in (2, 13)):
        return INK
    if x <= 3 or y <= 3 or x >= 12 or y >= 12:
        if x in (3, 12) and 3 <= y <= 12 or y in (3, 12) and 3 <= x <= 12:
            return GAP
        return EDGE_LIGHT if y == 1 or x == 1 else EDGE
    d = x + y - 15
    if abs(d) <= 1:
        return EDGE_LIGHT if d == -1 else EDGE
    if abs(d) == 2:
        return GAP
    return GAP if x in (6, 9) else PLANK_LIGHT if x in (4, 7, 10) else PLANK


def block(x, y):
    """A cut stone seen from above, with a sunken square."""
    if x in (0, 15) and y in (0, 15):
        return (0, 0, 0, 0)
    if x in (0, 15) or y in (0, 15):
        return STONE_INK
    if x == 1 or y == 1:
        return STONE_LIGHT
    if x == 14 or y == 14:
        return STONE_DARK
    if 4 <= x <= 11 and 4 <= y <= 11:
        if x == 4 or y == 4:
            return STONE_DARK
        if x == 11 or y == 11:
            return STONE_LIGHT
    return STONE


if __name__ == "__main__":
    write_png("crate", 16, 16, crate)
    write_png("block", 16, 16, block)
