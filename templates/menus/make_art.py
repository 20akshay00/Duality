"""Writes the menu views' art into art/menus/ (python make_art.py; no packages needed).

panel.png is a nine-patch image (NinePatchRect), cut by the margins in its import settings. cursor.png
is the 8x8 arrow beside the focused entry. track.png (64x16) and knob.png (16x16) are a slider's.
A game that copies a view owns these files: redraw them in any editor, keeping the sizes.
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art", "menus")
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
    print("wrote art/menus/%s.png (%dx%d)" % (name, width, height))


def write_import(name, settings):
    with open(os.path.join(ART, name + ".import.json"), "w", newline="\n") as f:
        f.write(settings + "\n")
    print("wrote art/menus/%s.import.json" % name)


def rgb(r, g, b):
    return (r, g, b, 255)


# The dialogue box's colours (templates/dialogue/make_art.py), so the views match.
INK = rgb(10, 8, 30)
GOLD = rgb(230, 210, 150)
GOLD_DARK = rgb(176, 140, 72)
NAVY = rgb(28, 30, 70)
WELL = rgb(16, 17, 44)
WELL_EDGE = rgb(48, 52, 104)


def rounded_depth(x, y, width, height, radius):
    """How deep a pixel's centre is inside a box with rounded corners; negative outside."""
    cx = min(max(x + 0.5, radius), width - radius)
    cy = min(max(y + 0.5, radius), height - radius)
    return radius - math.hypot(x + 0.5 - cx, y + 0.5 - cy)


def panel(x, y):
    """The window: an ink outline, a 2-pixel gold border, a flat fill."""
    d = rounded_depth(x, y, 48, 48, 9)
    if d < 0:
        return CLEAR
    return INK if d < 1 else GOLD if d < 3 else NAVY


def cursor(x, y):
    """An arrow pointing right, with a dark outline."""
    half = (7 - x) / 2 + 0.5
    d = half - abs(y + 0.5 - 4)
    if x > 6 or d < 0:
        return CLEAR
    return INK if d < 1 or x in (0, 6) else GOLD


def track(x, y):
    """A slider's groove, 6 pixels high across the middle."""
    d = rounded_depth(x, y - 5, 64, 6, 3)
    if y < 5 or y > 10 or d < 0:
        return CLEAR
    if d < 1:
        return INK
    return WELL if y < 9 else WELL_EDGE


def knob(x, y):
    """A slider's knob: a gold disc, darker below."""
    d = 6 - math.hypot(x + 0.5 - 8, y + 0.5 - 8)
    if d < 0:
        return CLEAR
    if d < 1:
        return INK
    return GOLD_DARK if y > 9 else GOLD


if __name__ == "__main__":
    write_png("panel", 48, 48, panel)
    write_import("panel", '{ "ninePatch": [16, 16, 16, 16] }')
    write_png("cursor", 8, 8, cursor)
    write_png("track", 64, 16, track)
    write_png("knob", 16, 16, knob)
