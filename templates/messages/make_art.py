"""Writes the message log view's art into art/messages/ (python make_art.py; no packages needed).

The frame is a nine-patch image (NinePatchRect), cut by the margins in its import settings; the
arrow is an 8x8 sprite. A game that copies the view owns these files: redraw them in any editor,
keeping the sizes.
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art", "messages")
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
    print("wrote art/messages/%s.png (%dx%d)" % (name, width, height))


def write_import(name, settings):
    with open(os.path.join(ART, name + ".import.json"), "w", newline="\n") as f:
        f.write(settings + "\n")
    print("wrote art/messages/%s.import.json" % name)


def rgb(r, g, b):
    return (r, g, b, 255)


INK = rgb(8, 10, 20)        # the outline
STEEL = rgb(170, 186, 210)  # the border
SLATE = rgb(24, 32, 52)     # the fill
AMBER = rgb(255, 210, 110)  # the arrow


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


def arrow_down(x, y):
    """An 8x8 arrow pointing down, with a dark outline: the line waits for the button."""
    half = (7 - y) / 2 + 0.5  # half width of the row, narrowing to a point at y 7
    d = half - abs(x + 0.5 - 4)
    if y > 6 or d < 0:
        return CLEAR
    return INK if d < 1 or y == 0 or y == 6 else AMBER


if __name__ == "__main__":
    # The frame: 32x32, margins 8 (corners 8x8, edges and centre repeated).
    write_png("frame", 32, 32, rounded_panel(32, 5, INK, STEEL, SLATE, 1))
    write_import("frame", '{ "ninePatch": [8, 8, 8, 8] }')
    write_png("more", 8, 8, arrow_down)
