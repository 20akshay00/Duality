"""Writes the inventory view's art into art/items/ (python make_art.py; no packages needed).

inventory.png is the whole bottom screen as one image layer (a Background2D): the window, the 8x4
grid of 24-pixel slots and the line over the description. Drawing the slots into the layer instead
of as sprites leaves the 128 sprites a screen for the icons (one a slot) and the cursor.
cursor.png is the focus frame, a 32x32 sprite around a slot. icons.png is the icon sheet, 16x16 frames
in a row (icons.import.json: "frameSize"); data/items.json's "icon" is a frame number in it.
A game that copies the view owns these files: redraw them in any editor, keeping the sizes and the
slots' places (the scene's grid sits on them).
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art", "items")
CLEAR = (0, 0, 0, 0)

# The slots in screen pixels: the scene's Grid (a ScrollContainer) has the same box.
GRID_LEFT, GRID_TOP, SLOT, COLUMNS, ROWS = 32, 32, 24, 8, 4
DIVIDER_Y = 136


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
    print("wrote art/items/%s.png (%dx%d)" % (name, width, height))


def write_import(name, settings):
    with open(os.path.join(ART, name + ".import.json"), "w", newline="\n") as f:
        f.write(settings + "\n")
    print("wrote art/items/%s.import.json" % name)


def rgb(r, g, b):
    return (r, g, b, 255)


# The dialogue box's colours (templates/dialogue/make_art.py), so the two views match.
INK = rgb(10, 8, 30)
GOLD = rgb(230, 210, 150)
GOLD_DARK = rgb(176, 140, 72)
NAVY = rgb(28, 30, 70)
WELL = rgb(16, 17, 44)      # a slot's inside
WELL_EDGE = rgb(48, 52, 104)


def inventory(x, y):
    """The window filling the screen, its slots and the description's divider."""
    # The window's frame: ink, then a 2-pixel gold border, rounded corners of radius 6.
    r = 6
    cx = min(max(x + 0.5, r), 256 - r)
    cy = min(max(y + 0.5, r), 192 - r)
    d = r - math.hypot(x + 0.5 - cx, y + 0.5 - cy)
    if d < 0:
        return INK
    if d < 1:
        return INK
    if d < 3:
        return GOLD
    if d < 4:
        return GOLD_DARK
    # The slots: a 20x20 well inside each 24x24 cell, its top and left edges lit.
    gx, gy = x - GRID_LEFT, y - GRID_TOP
    if 0 <= gx < SLOT * COLUMNS and 0 <= gy < SLOT * ROWS:
        sx, sy = gx % SLOT, gy % SLOT
        if 2 <= sx < 22 and 2 <= sy < 22:
            if sx == 2 or sy == 2:
                return INK
            if sx == 21 or sy == 21:
                return WELL_EDGE
            return WELL
        return NAVY
    if y == DIVIDER_Y and 12 <= x < 244:
        return GOLD_DARK
    return NAVY


def cursor(x, y):
    """The focus frame: a 2-pixel gold square just outside a slot's well, with ink either side."""
    d = max(abs(x + 0.5 - 16), abs(y + 0.5 - 16))  # 16 is the sprite's centre
    if 11 <= d < 12 or 14 <= d < 15:
        return INK
    if 12 <= d < 14:
        return GOLD
    return CLEAR


def icon_potion(x, y):
    hx, hy = x - 7.5, y - 10
    if 5 <= x <= 10 and 1 <= y <= 2:
        return rgb(150, 100, 60)  # the cork
    if 6 <= x <= 9 and 3 <= y <= 5:
        return INK if x in (6, 9) else rgb(190, 220, 240)  # the neck
    d = 5.5 - math.hypot(hx, hy)
    if d < 0:
        return CLEAR
    if d < 1:
        return INK
    if hx < -1 and hy < -1:
        return rgb(255, 170, 170)  # the shine
    return rgb(210, 40, 60) if hy > -2 else rgb(190, 220, 240)


def icon_key(x, y):
    bow = math.hypot(x - 4.5, y - 7.5)  # the ring held in the hand
    if 1.5 <= bow < 2.8:
        return GOLD
    if 2.8 <= bow < 3.8:
        return INK
    if 8 <= x <= 14 and 7 <= y <= 8:
        return GOLD  # the shaft
    if (x in (11, 13)) and 9 <= y <= 10:
        return GOLD_DARK  # the bit
    if 8 <= x <= 14 and y in (6, 9):
        return INK
    return CLEAR


def icon_pebble(x, y):
    d = 1 - ((x - 7.5) / 6) ** 2 - ((y - 9) / 4.5) ** 2
    if d < 0:
        return CLEAR
    if d < 0.25:
        return INK
    return rgb(170, 170, 160) if y < 8 else rgb(120, 120, 115)


def icon_coin(x, y):
    d = 6 - math.hypot(x - 7.5, y - 7.5)
    if d < 0:
        return CLEAR
    if d < 1:
        return INK
    if d < 2:
        return GOLD_DARK
    if 7 <= x <= 8 and 5 <= y <= 10:
        return GOLD_DARK  # the mark
    return GOLD


ICONS = [icon_potion, icon_key, icon_pebble, icon_coin]  # frames 0, 1, 2, 3


def icons(x, y):
    return ICONS[x // 16](x % 16, y)


if __name__ == "__main__":
    write_png("inventory", 256, 192, inventory)
    write_png("cursor", 32, 32, cursor)
    write_png("icons", 16 * len(ICONS), 16, icons)
    write_import("icons", '{ "frameSize": [16, 16] }')
