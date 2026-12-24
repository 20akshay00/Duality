"""Writes the lobby's art into art/lobby/ (python make_art.py; no packages needed).

window.png is the whole bottom screen as one image layer (a Background2D): the window and the lines
between its three parts. cursor.png is the arrow beside the focused row, a 16x16 sprite. A game that
copies the lobby owns these files: redraw them in any editor, keeping the sizes.
"""
import math
import os
import struct
import zlib

ART = os.path.join(os.path.dirname(os.path.abspath(__file__)), "art", "lobby")
CLEAR = (0, 0, 0, 0)
# The lines over and under the scene's rows (Row0 to Row5).
LIST_TOP, LIST_BOTTOM = 42, 148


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
    os.makedirs(ART, exist_ok=True)
    with open(os.path.join(ART, name + ".png"), "wb") as f:
        f.write(png)
    print("wrote art/lobby/%s.png (%dx%d)" % (name, width, height))


def rgb(r, g, b):
    return (r, g, b, 255)


# The dialogue box's and the inventory's colours (templates/items/make_art.py), so the views match.
INK = rgb(10, 8, 30)
GOLD = rgb(230, 210, 150)
GOLD_DARK = rgb(176, 140, 72)
NAVY = rgb(28, 30, 70)
WELL = rgb(16, 17, 44)


def window(x, y):
    # Ink, then a 2-pixel gold border, rounded corners of radius 6.
    r = 6
    cx = min(max(x + 0.5, r), 256 - r)
    cy = min(max(y + 0.5, r), 192 - r)
    d = r - math.hypot(x + 0.5 - cx, y + 0.5 - cy)
    if d < 1:
        return INK
    if d < 3:
        return GOLD
    if d < 4:
        return GOLD_DARK
    if y in (LIST_TOP, LIST_BOTTOM) and 12 <= x < 244:
        return GOLD_DARK
    if LIST_TOP < y < LIST_BOTTOM and 12 <= x < 244:
        return WELL
    return NAVY


def cursor(x, y):
    # An arrow pointing right, outlined, 7 pixels wide.
    def inside(px, py):
        return 4 <= px <= 9 and abs(py - 7.5) <= (9.5 - px)
    if inside(x, y):
        return GOLD
    if any(inside(x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
        return INK
    return CLEAR


write_png("window", 256, 192, window)
write_png("cursor", 16, 16, cursor)
