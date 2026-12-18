"""Writes the showcase's background art into art/ (python make_art.py; no packages needed).

Every image is built from 8x8 cells chosen from small sets, so each stays well inside a
screen's 1023 image tiles. The track's shape is also in source/track.h (the car's on-road
test): keep the two in step.
"""
import math
import os
import random
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art")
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
    with open(os.path.join(ART, name + ".png"), "wb") as f:
        f.write(png)
    print("wrote art/%s.png (%dx%d)" % (name, width, height))


def rgb(r, g, b):
    return (r, g, b, 255)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3)) + (255,)


# --- floor: a neon grid, 128 x 128, repeating ---------------------------------------------------
def floor(x, y):
    gx, gy = x % 32, y % 32
    if gx < 2 and gy < 2:
        return rgb(120, 255, 255)
    if gx < 2 or gy < 2:
        return rgb(255, 40, 170)
    if (x // 32 + y // 32) % 2:
        return rgb(18, 8, 44)
    return rgb(10, 4, 28)


# --- sky: a retro sunset, 256 x 64; a striped sun on the horizon -------------------------------
STARS = random.Random(7)
SKY_STARS = {(STARS.randrange(256), STARS.randrange(30)) for _ in range(28)}


def sky(x, y):
    band = y // 8
    top, bottom = (16, 4, 40), (200, 60, 120)
    colour = mix(top, bottom, band / 7)
    dx, dy = x - 128, y - 64
    if dx * dx + dy * dy < 34 * 34:
        stripe = y >= 40 and (y // 3) % 2 == 0 and y < 62
        if not stripe:
            return mix((255, 230, 90), (255, 90, 60), max(0, (y - 30)) / 34)
    if (x, y) in SKY_STARS:
        return rgb(255, 240, 255)
    return colour


# --- cave: 256 x 448, rock with a winding passage across both screens --------------------------
CAVE_W, CAVE_H = 32, 56  # cells


def passage(cx, cy):
    centre = 16 + 9 * math.sin(cy * 0.16) + 3 * math.sin(cy * 0.41)
    half = 5 + (2 if cy % 14 in (5, 6, 7, 8) else 0)  # chambers
    return abs(cx + 0.5 - centre) < half


def cave_cell(cx, cy):
    if passage(cx, cy):
        edge = not all(passage(cx + dx, cy + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        return "edge" if edge else ("floorA" if (cx * 7 + cy * 3) % 5 else "floorB")
    return "rock%d" % ((cx * 13 + cy * 7 + (cx * cy) % 3) % 3)


def cave_tile(kind, x, y):
    if kind.startswith("rock"):
        v = int(kind[4])
        base = [(46, 38, 52), (54, 44, 58), (40, 34, 48)][v]
        if (x + y * 3 + v) % 7 == 0:
            return rgb(70, 60, 76)
        if (x * 5 + y + v) % 11 == 0:
            return rgb(28, 24, 34)
        return rgb(*base)
    if kind == "edge":
        return rgb(84, 70, 64) if (x + y) % 4 == 0 else rgb(64, 54, 52)
    if kind == "floorB" and (x * y) % 9 == 4:
        return rgb(40, 52, 44)
    return rgb(30, 40, 36)


def cave(x, y):
    return cave_tile(cave_cell(x // 8, y // 8), x % 8, y % 8)


# --- murals: 256 x 448, runes on the passage floor, hidden but for the fireflies' light -----------
RUNES = []
for seed in range(12):
    r = random.Random(100 + seed)
    strokes = set()
    for _ in range(3):
        x0, y0 = r.randrange(1, 7), r.randrange(1, 7)
        horizontal = r.random() < 0.5
        for i in range(r.randrange(3, 6)):
            p = (min(6, x0 + i), y0) if horizontal else (x0, min(6, y0 + i))
            strokes.add(p)
    RUNES.append(strokes)


def mural(x, y):
    cx, cy = x // 8, y // 8
    if not passage(cx, cy) or cave_cell(cx, cy) == "edge" or not (2 <= cy % 7 <= 3):
        return CLEAR
    rune = RUNES[(cx * 5 + cy * 3) % len(RUNES)]
    if (x % 8, y % 8) in rune:
        return rgb(255, 210, 80) if cy % 14 < 7 else rgb(90, 240, 255)
    return CLEAR


# --- night: 256 x 192, a lake's far shore; flipped, it is its own reflection -----------------------
NIGHT_STARS = {(STARS.randrange(256), STARS.randrange(110)) for _ in range(70)}


def ridge(x, base, a, b):
    return base + a * math.sin(x * 0.035 + b) + 0.5 * a * math.sin(x * 0.11 + 2 * b)


def night(x, y):
    if y >= ridge(x, 168, 6, 2.0):
        return rgb(8, 12, 26)
    if y >= ridge(x, 140, 14, 0.5):
        return rgb(18, 24, 50)
    dx, dy = x - 192, y - 44
    if dx * dx + dy * dy < 15 * 15:
        return rgb(240, 236, 200) if dx * dx + (dy + 3) ** 2 > 40 or (x + y) % 5 else rgb(210, 205, 170)
    if (x, y) in NIGHT_STARS:
        return rgb(230, 230, 255)
    return mix((6, 8, 30), (40, 60, 120), (y // 8) / 23)


# --- water: 256 x 192, streaks of light on blue, repeating every 64 x 16 ---------------------------
def water(x, y):
    u, v = x % 64, y % 16
    streak = (v == 3 and 8 <= u < 30) or (v == 11 and 36 <= u < 60)
    return rgb(110, 190, 230) if streak else rgb(24, 70, 120)


# --- track: 512 x 512, a rounded loop (source/track.h has the same shape) ---------------------------
TRACK_CENTRE, TRACK_HALF, TRACK_CORNER, TRACK_WIDTH = (256, 256), (190, 160), 100, 24


def track_distance(px, py):
    qx = abs(px - TRACK_CENTRE[0]) - (TRACK_HALF[0] - TRACK_CORNER)
    qy = abs(py - TRACK_CENTRE[1]) - (TRACK_HALF[1] - TRACK_CORNER)
    outside = math.hypot(max(qx, 0), max(qy, 0))
    return outside + min(max(qx, qy), 0) - TRACK_CORNER


def road(cx, cy):
    return abs(track_distance(cx * 8 + 4, cy * 8 + 4)) < TRACK_WIDTH


def track_cell(cx, cy):
    if road(cx, cy):
        if cx == 32 and cy > 32:
            return "start"
        if not all(road(cx + dx, cy + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
            return "curb"
        return "roadA" if (cx + cy) % 3 else "roadB"
    h = (cx * 73 + cy * 151 + cx * cy * 7) % 97
    return "tree" if h < 4 else ("grassA" if (cx + cy) % 2 else "grassB")


def track(x, y):
    cx, cy, u, v = x // 8, y // 8, x % 8, y % 8
    kind = track_cell(cx, cy)
    if kind == "start":
        return rgb(240, 240, 240) if (u // 4 + v // 4) % 2 else rgb(20, 20, 20)
    if kind == "curb":
        return rgb(230, 40, 40) if ((cx + cy) % 2) else rgb(240, 240, 240)
    if kind.startswith("road"):
        return rgb(70, 70, 80) if kind == "roadA" or (u + v) % 6 else rgb(84, 84, 94)
    if kind == "tree":
        d = (u - 3.5) ** 2 + (v - 3.5) ** 2
        return rgb(20, 90, 40) if d < 10 else rgb(50, 150, 60)
    return rgb(56, 160, 64) if kind == "grassA" else rgb(48, 146, 58)


# --- dialogue frames: nine-patch art (NinePatchRect), cut by margins in their import settings -------

def rounded_panel(size, radius, outline, border, fill, border_width):
    """A square panel with rounded corners: a dark outline, a light border, a flat fill."""
    def pixel(x, y):
        # Distance outside the rounded rectangle's inner corner circles (0 inside the straight parts).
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


def write_import(name, settings):
    with open(os.path.join(ART, name + ".import.json"), "w", newline="\n") as f:
        f.write(settings + "\n")
    print("wrote art/%s.import.json" % name)


if __name__ == "__main__":
    os.makedirs(ART, exist_ok=True)
    write_png("floor", 128, 128, floor)
    write_png("sky", 256, 64, sky)
    write_png("cave", 256, 448, cave)
    write_png("murals", 256, 448, mural)
    write_png("night", 256, 192, night)
    write_png("water", 256, 192, water)
    write_png("track", 512, 512, track)
    # A dialogue box: 48x48, margins 16 (corners 16x16, edges and centre repeated).
    write_png("dialogue_box", 48, 48, rounded_panel(48, 9, rgb(10, 8, 30), rgb(230, 210, 150), rgb(28, 30, 70), 2))
    write_import("dialogue_box", '{ "ninePatch": [16, 16, 16, 16] }')
    # A speech bubble: 24x24, margins 8.
    write_png("bubble", 24, 24, rounded_panel(24, 6, rgb(20, 20, 30), rgb(255, 255, 255), rgb(250, 250, 240), 1))
    write_import("bubble", '{ "ninePatch": [8, 8, 8, 8] }')
