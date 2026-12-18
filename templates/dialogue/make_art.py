"""Writes the dialogue views' art into art/dialogue/ (python make_art.py; no packages needed).

The frames are nine-patch images (NinePatchRect), cut by the margins in their import settings;
the arrows and the bubble's tail are 8x8 sprites; the portrait is a 32x32 placeholder to draw over.
A game that copies a view owns these files: redraw them in any editor, keeping the sizes.
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art", "dialogue")
CLEAR = (0, 0, 0, 0)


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
    print("wrote art/dialogue/%s.png (%dx%d)" % (name, width, height))


def write_import(name, settings):
    with open(os.path.join(ART, name + ".import.json"), "w", newline="\n") as f:
        f.write(settings + "\n")
    print("wrote art/dialogue/%s.import.json" % name)


def rgb(r, g, b):
    return (r, g, b, 255)


INK = rgb(10, 8, 30)        # outlines
GOLD = rgb(230, 210, 150)   # the box's border, the arrows
GOLD_DARK = rgb(176, 140, 72)
NAVY = rgb(28, 30, 70)      # the box's fill
PAPER = rgb(250, 250, 240)  # the bubble's fill


def rounded_panel(size, radius, outline, border, fill, border_width):
    """A square panel with rounded corners: an outline, a border, a flat fill."""
    def pixel(x, y):
        cx = min(max(x + 0.5, radius), size - radius)
        cy = min(max(y + 0.5, radius), size - radius)
        d = radius - math.hypot(x + 0.5 - cx, y + 0.5 - cy)  # depth inside the shape, in pixels
        if d < 0:
            return CLEAR
        if d < 1:
            return outline
        if d < 1 + border_width:
            return border
        return fill
    return pixel


def triangle(points_down, fill):
    """An 8x8 arrow with a dark outline: pointing down, or to the right."""
    def pixel(x, y):
        if not points_down:
            x, y = y, x
        half = (7 - y) / 2 + 0.5  # half width of the row, narrowing to a point at y 7
        d = half - abs(x + 0.5 - 4)
        if y > 6 or d < 0:
            return CLEAR
        return INK if d < 1 or y == 0 or y == 6 else fill
    return pixel


def bubble_tail(x, y):
    """Drawn over the bubble's bottom edge: two rows of fill hide the edge, then a point."""
    half = 3.5 - y * 0.55
    d = half - abs(x + 0.5 - 4)
    if d < 0:
        return CLEAR
    if y < 2:
        return PAPER if d >= 1 else INK
    return INK if d < 1 or y == 7 else PAPER


def portrait(x, y):
    """A placeholder face, 32x32 in a frame: replace it with the game's speakers."""
    if x in (0, 31) or y in (0, 31):
        return INK
    if x in (1, 30) or y in (1, 30):
        return GOLD
    hx, hy = x - 15.5, y - 17
    if (hx / 9.5) ** 2 + (hy / 11) ** 2 < 1:  # the face
        if y < 12 or ((hx / 9.5) ** 2 + ((y - 9) / 6) ** 2 < 1):
            return rgb(70, 52, 40)  # hair
        if y in (16, 17) and abs(abs(hx) - 4) < 1:
            return INK  # eyes
        if y == 23 and abs(hx) < 3:
            return rgb(150, 70, 60)  # mouth
        return rgb(236, 196, 160)
    if y > 26 and abs(hx) < 13:
        return rgb(60, 110, 150)  # shoulders
    return rgb(110, 140, 190)  # the backdrop


if __name__ == "__main__":
    # The box: 48x48, margins 16 (corners 16x16, edges and centre repeated).
    write_png("box", 48, 48, rounded_panel(48, 9, INK, GOLD, NAVY, 2))
    write_import("box", '{ "ninePatch": [16, 16, 16, 16] }')
    # The name plate: 24x24, margins 8.
    write_png("name_plate", 24, 24, rounded_panel(24, 5, INK, GOLD_DARK, GOLD, 1))
    write_import("name_plate", '{ "ninePatch": [8, 8, 8, 8] }')
    # The speech bubble: 24x24, margins 8.
    write_png("bubble", 24, 24, rounded_panel(24, 6, INK, rgb(255, 255, 255), PAPER, 1))
    write_import("bubble", '{ "ninePatch": [8, 8, 8, 8] }')
    write_png("bubble_tail", 8, 8, bubble_tail)
    write_png("more", 8, 8, triangle(True, GOLD))
    write_png("cursor", 8, 8, triangle(False, GOLD))
    write_png("portraits/guide", 32, 32, portrait)
