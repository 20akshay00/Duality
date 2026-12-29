"""Draws the lantern courtyard tutorial's 2D art (python make_art.py; no packages needed).

Writes the same PNGs into this folder's art/ and the starter's (../lantern_courtyard_start/art/), so
the two never differ. The 3D art (the courtyard, the lamplighter, the lantern) is made by the Blender
scripts in models/.

hud            the bottom screen's background, 256 x 192: the night sky over the courtyard's wall, a
               panel for the counts at the top
flare_button   the flare button, four 64 x 64 frames side by side: normal, pressed, focused, disabled
"""
import math
import os
import random
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUTPUTS = [os.path.join(HERE, "art"), os.path.join(HERE, "..", "lantern_courtyard_start", "art")]
CLEAR = (0, 0, 0, 0)

# 4x4 ordered dither: a pixel takes the lighter colour when its fraction beats the threshold.
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]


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
    for folder in OUTPUTS:
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, name + ".png"), "wb") as f:
            f.write(png)
    print("wrote art/%s.png (%dx%d)" % (name, width, height))


def rgb(r, g, b):
    return (r, g, b, 255)


def dithered(ramp, t, x, y):
    """A colour from ramp (dark to light) at t in 0..1, the steps between colours dithered."""
    t = min(max(t, 0.0), 0.9999) * (len(ramp) - 1)
    i = int(t)
    if i + 1 < len(ramp) and (t - i) * 16 > BAYER[y % 4][x % 4] + 0.5:
        return ramp[i + 1]
    return ramp[i]


# The courtyard's night: violet shade, a pale moon, cyan glows (examples/hedge_wizard's "mystic" palette).
SKY = [rgb(22, 14, 48), rgb(34, 22, 70), rgb(50, 34, 96), rgb(70, 50, 120)]
STONE = [rgb(40, 32, 66), rgb(58, 48, 90), rgb(78, 66, 112), rgb(100, 86, 132)]
PANEL = [rgb(16, 12, 34), rgb(26, 20, 50)]
EDGE = rgb(120, 100, 160)
STAR = rgb(200, 220, 255)
GLOW = [rgb(255, 176, 64), rgb(255, 208, 96), rgb(255, 236, 168), rgb(255, 250, 230)]
GREY = [rgb(56, 52, 72), rgb(80, 76, 96), rgb(108, 104, 124), rgb(140, 136, 156)]


def hud():
    rand = random.Random(4)
    stars = {(rand.randrange(256), rand.randrange(48, 150)) for _ in range(40)}
    # The wall's top edge: blocks of uneven height along the bottom of the screen.
    tops = []
    x = 0
    while x < 256:
        w = rand.randrange(26, 44)
        tops.append((x, x + w, 150 + rand.randrange(-8, 6)))
        x += w

    def wall_top(px):
        for x0, x1, top in tops:
            if x0 <= px < x1:
                return top, x0, x1
        return 160, 0, 256

    def pixel(x, y):
        # The panel at the top, its lower edge a line of the pale stone.
        if y < 40:
            if y == 39 or (y == 0) or x in (0, 255):
                return EDGE
            return PANEL[(x // 4 + y // 4) % 2 == 0 and y > 36]
        top, x0, x1 = wall_top(x)
        if y >= top:
            # Wall blocks: lit from the top, a dark joint between blocks and between courses.
            if x == x0 or (y - top) % 22 == 21:
                return STONE[0]
            return dithered(STONE, 0.95 - (y - top) / 50.0, x, y)
        if (x, y) in stars:
            return STAR
        return dithered(SKY, (y - 40) / 130.0, x, y)

    write_png("hud", 256, 192, pixel)


def flare_button():
    """A round button with a lantern on it, its glow behind; pressed: darker and lower; focused: a ring;
    disabled: grey, no glow."""
    size = 64

    def lantern(x, y):
        """1 inside the lantern's panes, 2 on its frame, 0 outside (a 20 x 30 lantern in the middle)."""
        cx = 32
        if 26 <= y <= 28 and abs(x + 0.5 - cx) <= 3:
            return 2                                      # the finial
        if 28 < y <= 34 and abs(x + 0.5 - cx) <= (y - 28) * 1.6 + 1:
            return 2                                      # the roof
        if 34 < y <= 47:
            if abs(x + 0.5 - cx) <= 8:
                return 2 if abs(x + 0.5 - cx) > 6 or y in (35, 47) or x == cx else 1
        if 47 < y <= 50 and abs(x + 0.5 - cx) <= 9:
            return 2                                      # the base
        return 0

    def frame(f, x, y):
        pressed, focused, disabled = f == 1, f == 2, f == 3
        dy = 2 if pressed else 0
        d = math.hypot(x + 0.5 - 32, y + 0.5 - 32 - dy)
        if focused and 29.5 <= d < 31.5:
            return GLOW[3]
        if d >= 28:
            return CLEAR
        if d >= 26:
            return GREY[1] if disabled else EDGE
        part = lantern(x, y - dy)
        ramp = GREY if disabled else GLOW
        if part == 2:
            return GREY[0] if disabled else PANEL[0]
        if part == 1:
            return ramp[3] if (y - dy) < 41 else ramp[2]
        # Behind the lantern: its glow, strongest round the panes (darker when pressed).
        glow = max(0.0, 1 - math.hypot(x + 0.5 - 32, y + 0.5 - 41 - dy) / 22)
        if disabled:
            return dithered([PANEL[1], GREY[0]], glow, x, y)
        return dithered([PANEL[1], SKY[3], GLOW[0], GLOW[1]], glow * (0.75 if pressed else 1.0), x, y)

    write_png("flare_button", size * 4, size, lambda x, y: frame(x // size, x % size, y))


hud()
flare_button()
