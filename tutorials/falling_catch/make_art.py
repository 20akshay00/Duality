"""Draws the falling-catch tutorial's art (python make_art.py; no packages needed).

Writes the same PNGs into this folder's art/ and the starter's (../falling_catch_start/art/), so
the two never differ. Backgrounds are 256 x 192, one per screen (768 tiles, under a screen's 1023);
sprites keep to 15 colours so each is 4 bits per pixel.
"""
import math
import os
import random
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUTPUTS = [os.path.join(HERE, "art"), os.path.join(HERE, "..", "falling_catch_start", "art")]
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
    frac = t - i
    if i + 1 < len(ramp) and frac * 16 > BAYER[y % 4][x % 4] + 0.5:
        return ramp[i + 1]
    return ramp[i]


SKY = [rgb(96, 160, 232), rgb(120, 180, 240), rgb(148, 200, 244), rgb(176, 218, 248), rgb(204, 232, 250)]
LEAVES = [rgb(16, 48, 32), rgb(28, 76, 40), rgb(44, 108, 48), rgb(72, 144, 56), rgb(116, 180, 72)]
BARK = [rgb(56, 36, 28), rgb(88, 60, 40), rgb(120, 86, 56)]
CLOUD = [rgb(168, 196, 228), rgb(212, 228, 244), rgb(248, 250, 252)]


class Blobs:
    """Overlapping circles drawn back to front, each lit from the top left."""

    def __init__(self, circles):
        self.circles = circles  # (cx, cy, r), later ones in front

    def hit(self, x, y):
        for cx, cy, r in reversed(self.circles):
            dx, dy = x + 0.5 - cx, y + 0.5 - cy
            d = math.hypot(dx, dy)
            if d <= r:
                light = 0.55 - 0.45 * (dx + dy) / (r * 1.414) - 0.25 * (d / r) ** 4
                return light, r - d
        return None


def clouds(seed, specs):
    rand = random.Random(seed)
    circles = []
    for cx, cy, w in specs:
        for _ in range(w // 6):
            circles.append((cx + rand.uniform(-w / 2, w / 2), cy + rand.uniform(-3, 3), rand.uniform(6, 11)))
    return Blobs(circles)


def cloud_colour(blobs, x, y):
    hit = blobs.hit(x, y)
    if hit is None:
        return None
    light, _ = hit
    return dithered(CLOUD, 0.35 + light * 0.9, x, y)


# --- top screen: sky and the orchard tree's canopy along the top ------------------------------
def canopy_blobs():
    rand = random.Random(3)
    circles = []
    x = -10.0
    while x < 270:  # a back row hanging lower, then a front row along the top edge
        circles.append((x, rand.uniform(18, 34), rand.uniform(12, 18)))
        x += rand.uniform(12, 20)
    x = -6.0
    while x < 270:
        circles.append((x, rand.uniform(2, 16), rand.uniform(14, 22)))
        x += rand.uniform(14, 22)
    return Blobs(circles)


CANOPY = canopy_blobs()
TOP_CLOUDS = clouds(11, [(60, 96, 56), (190, 128, 70), (120, 162, 40)])
LEAF_NOISE = random.Random(5)
LEAF_SPECKS = {(LEAF_NOISE.randrange(256), LEAF_NOISE.randrange(56)) for _ in range(900)}
HANGING = [(34, 30), (92, 40), (151, 33), (213, 42)]  # little fruit left on the tree


def branch(x, y):
    """Two branches reaching out of the leaves, as (distance to centre line, width) or None."""
    for x0, y0, x1, y1, w in [(-4, 20, 70, 44, 3.5), (260, 26, 178, 48, 3.0)]:
        t = ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ((x1 - x0) ** 2 + (y1 - y0) ** 2)
        if 0 <= t <= 1:
            px, py = x0 + t * (x1 - x0), y0 + t * (y1 - y0)
            d = math.hypot(x - px, y - py)
            width = w * (1.0 - 0.5 * t)
            if d <= width:
                return y - py, width
    return None


def top(x, y):
    for fx, fy in HANGING:
        d = math.hypot(x + 0.5 - fx, y + 0.5 - fy)
        if d < 4.2:
            if x - fx < -1 and y - fy < -1 and d < 3:
                return rgb(255, 196, 180)
            return rgb(200, 40, 48) if d < 3.4 else rgb(120, 20, 36)
        if abs(x - fx) < 1 and fy - 7 <= y < fy - 3:
            return BARK[1]
    hit = CANOPY.hit(x, y)
    if hit is not None:
        light, inside = hit
        if inside < 1.2:
            return LEAVES[0]
        if (x, y) in LEAF_SPECKS:
            light += 0.25 if (x + y) % 2 else -0.25
        return dithered(LEAVES, light, x, y)
    b = branch(x, y)
    if b is not None:
        across, width = b
        return BARK[0] if across > width - 1.2 else BARK[2] if across < -width + 1.5 else BARK[1]
    c = cloud_colour(TOP_CLOUDS, x, y)
    if c is not None:
        return c
    return dithered(SKY, 0.15 + 0.5 * y / 192, x, y)


# --- bottom screen: the sky going on, far hills of trees, grass where the basket runs ----------
HILLS_FAR = [rgb(104, 160, 176), rgb(120, 176, 184)]
HILLS_NEAR = [rgb(60, 124, 88), rgb(76, 140, 92), rgb(96, 156, 96)]
GRASS = [rgb(40, 96, 40), rgb(60, 124, 44), rgb(88, 152, 52), rgb(124, 180, 64)]
SOIL = [rgb(72, 48, 32), rgb(100, 68, 40), rgb(132, 92, 56)]
FLOWERS = [rgb(248, 240, 220), rgb(248, 200, 72), rgb(232, 120, 160)]
BOTTOM_CLOUDS = clouds(17, [(200, 22, 50), (40, 44, 34)])
GROUND_Y = 168  # the soil's top edge; the grass above it is where the basket sits
rand_b = random.Random(9)
TREE_TOPS = [(rand_b.uniform(0, 256), rand_b.uniform(7, 11)) for _ in range(14)]
BLADES = {}
for _ in range(700):
    bx = rand_b.randrange(256)
    BLADES[bx] = max(BLADES.get(bx, 0), rand_b.randrange(2, 7))
BLOOMS = {(rand_b.randrange(256), rand_b.randrange(136, 162)): rand_b.randrange(3) for _ in range(40)}


def far_hill(x):
    return 98 + 6 * math.sin(x / 31.0) + 3 * math.sin(x / 11.0 + 1.3)


def near_hill(x):
    top = 122 + 5 * math.sin(x / 47.0 + 2.0)
    for tx, r in TREE_TOPS:  # round orchard trees on the near hill
        dx = x - tx
        if abs(dx) < r:
            top = min(top, 120 - math.sqrt(r * r - dx * dx) * 0.9)
    return top


def bottom(x, y):
    grass_top = 134 + 2 * math.sin(x / 13.0)
    if y >= GROUND_Y + 2 * math.sin(x / 9.0):
        depth = (y - GROUND_Y) / (192 - GROUND_Y)
        if (x * 7 + y * 13) % 23 == 0:
            return SOIL[2]
        return dithered(SOIL, 0.9 - depth, x, y)
    if (x, y) in BLOOMS:
        return FLOWERS[BLOOMS[(x, y)]]
    if y >= grass_top - BLADES.get(x, 0) * (1 if y < grass_top else 0):
        if y < grass_top:
            return GRASS[3]
        stripe = 0.15 * math.sin(x / 5.0 + y / 3.0)
        return dithered(GRASS, 0.95 - 0.8 * (y - grass_top) / (GROUND_Y - grass_top) + stripe, x, y)
    nh = near_hill(x)
    if y >= nh:
        # lit from the top left: rounder tree tops get a lit cap, the hill darkens downwards
        return dithered(HILLS_NEAR, 0.95 - (y - nh) / 6.0 - (y - 112) / 40.0, x, y)
    if y >= far_hill(x):
        return HILLS_FAR[0] if (x + y) % 3 == 0 else HILLS_FAR[1]
    c = cloud_colour(BOTTOM_CLOUDS, x, y)
    if c is not None:
        return c
    return dithered(SKY, 0.65 + 0.35 * y / 110, x, y)


# --- the basket: 32 x 24 wicker, a rim on top, open at the top --------------------------------
WICKER = [rgb(64, 36, 20), rgb(112, 68, 32), rgb(160, 104, 48), rgb(204, 148, 80), rgb(236, 196, 128)]


def basket(x, y):
    left, right = 1 + y * 0.12, 31 - y * 0.12  # sides lean inward to the bottom
    if y < 2 or y > 22 or x < left or x >= right:
        return CLEAR
    if x < left + 1 or x >= right - 1 or y == 22:
        return WICKER[0]
    if y < 6:  # the rim: a twisted rope
        if y == 2:
            return WICKER[0]
        twist = (x + y * 2) % 6
        return WICKER[4] if twist < 2 else WICKER[3] if twist < 4 else WICKER[2]
    if y == 6:
        return WICKER[0]
    row = (y - 7) // 3
    cell = (x + (row % 2) * 2) % 4  # weave: strips alternate over and under each row
    shade = 0.45 + 0.4 * (1 - (x - 16) ** 2 / 256.0) - 0.2 * (y - 7) / 15
    if (y - 7) % 3 == 2:
        return WICKER[0] if cell in (0, 1) else WICKER[1]
    level = 3 if cell in (0, 1) and shade > 0.5 else 2 if shade > 0.35 else 1
    if cell == 3:
        level -= 1
    return WICKER[level]


# --- fruit: apple, pear, plum, 16 x 16 frames in one 48 x 16 sheet (14 colours) ---------------
OUTLINE = rgb(40, 20, 28)
STEM = rgb(96, 60, 32)
LEAF = [rgb(48, 120, 48), rgb(104, 176, 64)]
SHINE = rgb(255, 248, 232)
APPLE = [rgb(136, 24, 40), rgb(200, 40, 48), rgb(240, 96, 80)]
PEAR = [rgb(136, 148, 40), rgb(192, 200, 64), rgb(236, 236, 128)]
PLUM = [rgb(64, 32, 96), rgb(112, 56, 152), rgb(168, 112, 200)]


def apple_shape(x, y):
    dx, dy = x + 0.5 - 8, y + 0.5 - 9.5
    notch = 1.2 if abs(dx) < 1.5 and dy < -4 else 0  # the dip where the stem goes in
    return math.hypot(dx * 1.02, dy * 1.1) + notch <= 6.4, dx, dy


def pear_shape(x, y):
    dx, dy = x + 0.5 - 8, y + 0.5 - 9.0
    neck = math.hypot(dx, dy + 2.6) <= 3.3  # a small circle on a big one
    body = math.hypot(dx, (dy - 2.4) * 1.08) <= 5.2
    return neck or body, dx, dy


def plum_shape(x, y):
    dx, dy = x + 0.5 - 8, y + 0.5 - 9.5
    return (dx / 5.4) ** 2 + (dy / 6.2) ** 2 <= 1.0, dx, dy


def fruit_pixel(shape, ramp, x, y, leaf):
    inside, dx, dy = shape(x, y)
    if inside:
        edge = any(not shape(x + ox, y + oy)[0] for ox, oy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        if edge:
            return OUTLINE
        if -4.2 < dx < -2.2 and -3.2 < dy < -1.2:
            return SHINE
        light = -(dx * 0.6 + dy * 0.8) / 6.0
        return ramp[2] if light > 0.25 else ramp[1] if light > -0.35 else ramp[0]
    if 7 <= x <= 8 and 1 <= y <= 4 and x == 8 - (y < 2):
        return STEM
    if leaf:  # a small leaf tilted up and to the right of the stem
        u = (x + 0.5 - 11) * 0.8 + (y + 0.5 - 2.5) * 0.6
        v = -(x + 0.5 - 11) * 0.6 + (y + 0.5 - 2.5) * 0.8
        if (u / 2.4) ** 2 + (v / 1.1) ** 2 <= 1.0:
            return LEAF[1] if v < 0 else LEAF[0]
    return CLEAR


def fruit(x, y):
    kind, fx = divmod(x, 16)
    shape, ramp, leaf = [(apple_shape, APPLE, True), (pear_shape, PEAR, True), (plum_shape, PLUM, False)][kind]
    return fruit_pixel(shape, ramp, fx, y, leaf)


# --- rock: 16 x 16, a grey lump with cracks ----------------------------------------------------
STONE = [rgb(36, 36, 44), rgb(72, 72, 84), rgb(112, 110, 120), rgb(152, 150, 156), rgb(196, 192, 192)]
ROCK_POINTS = [(8, 2), (12, 3), (14, 7), (14, 11), (11, 14), (5, 14), (2, 11), (2, 6), (4, 3)]


def rock_inside(x, y):
    px, py = x + 0.5, y + 0.5
    inside = False
    for i in range(len(ROCK_POINTS)):
        (x0, y0), (x1, y1) = ROCK_POINTS[i], ROCK_POINTS[i - 1]
        if (y0 > py) != (y1 > py) and px < x0 + (py - y0) * (x1 - x0) / (y1 - y0):
            inside = not inside
    return inside


def rock(x, y):
    if not rock_inside(x, y):
        return CLEAR
    if any(not rock_inside(x + ox, y + oy) for ox, oy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
        return STONE[0]
    if (x, y) in {(6, 6), (7, 7), (7, 8), (8, 9), (10, 5), (11, 6)}:
        return STONE[1]
    light = 0.55 - ((x - 8) * 0.6 + (y - 8) * 0.8) / 12.0
    if (x * 5 + y * 3) % 11 == 0:
        light -= 0.2
    return dithered(STONE[1:], light, x, y)


if __name__ == "__main__":
    write_png("top", 256, 192, top)
    write_png("bottom", 256, 192, bottom)
    write_png("basket", 32, 24, basket)
    write_png("fruit", 48, 16, fruit)
    write_png("rock", 16, 16, rock)
