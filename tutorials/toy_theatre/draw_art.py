"""Draws Toy Theatre's art and makes its map: python draw_art.py   (needs Pillow)

Everything is flat shapes in the one palette below, drawn at 8 times the size. Each pixel then takes the
colour that covers most of it, never a blend, so backgrounds and sprites get the same crisp edges.
The scenery is cut from cardboard: it has a pale edge where it was cut.
"""
import json
import math
import os

from PIL import Image, ImageDraw

UP = 8
HERE = os.path.dirname(os.path.abspath(__file__))
STARTER = os.path.join(HERE, "..", "toy_theatre_start")   # the folder a reader begins from

PALETTE = {
    "clear": (0, 0, 0),
    "ink": (33, 25, 49),
    "night": (41, 41, 82),      # the painted sky
    "dusk": (57, 57, 107),
    "plum": (90, 74, 123),
    "rose": (140, 99, 132),
    "pine": (49, 90, 115),      # the painted hills
    "teal": (66, 123, 132),
    "wood": (90, 57, 66),
    "oak": (140, 90, 82),
    "honey": (198, 140, 99),
    "sand": (222, 189, 165),
    "cream": (255, 239, 206),   # cut cardboard, paper
    "lamp": (255, 206, 107),
    "coral": (231, 107, 90),
    "brick": (173, 66, 82),     # the curtain
    "wine": (115, 41, 66),
    "moss": (66, 123, 82),
    "leaf": (123, 181, 90),
    "slate": (82, 82, 115),     # painted stone
    "stone": (123, 123, 148),
    "chalk": (165, 165, 181),
    "white": (247, 247, 255),
    "cloth": (198, 214, 239),   # shade on white
    "plank": (57, 41, 57),      # backstage
    "beam": (74, 49, 66),
}
NAMES = list(PALETTE)


class Art:
    def __init__(self, width, height):
        self.size = (width, height)
        self.image = Image.new("L", (width * UP, height * UP), 0)
        self.draw = ImageDraw.Draw(self.image)

    def poly(self, points, colour):
        self.draw.polygon([(x * UP, y * UP) for x, y in points], fill=NAMES.index(colour))

    def box(self, x0, y0, x1, y1, colour, r=0):
        self.draw.rounded_rectangle((x0 * UP, y0 * UP, x1 * UP - 1, y1 * UP - 1), r * UP, fill=NAMES.index(colour))

    def oval(self, x, y, rx, ry, colour, turn=0):
        c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
        ring = [(math.cos(a / 40 * math.pi) * rx, math.sin(a / 40 * math.pi) * ry) for a in range(80)]
        self.poly([(x + u * c - v * s, y + u * s + v * c) for u, v in ring], colour)

    def limb(self, points, r0, r1, colour):
        """A rounded stroke along a smooth curve through the points, from radius r0 to r1."""
        p = [points[0]] + list(points) + [points[-1]]
        steps = 24
        total = (len(points) - 1) * steps
        for i in range(total + 1):
            k, t = min(i // steps, len(points) - 2), 0
            t = i / steps - k
            a, b, c, d = p[k:k + 4]
            at = [0.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t
                         + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in (0, 1)]
            r = r0 + (r1 - r0) * i / total
            self.oval(at[0], at[1], r, r, colour)

    def pixels(self):
        used = [i for i, count in enumerate(self.image.histogram()) if count]
        shares = [self.image.point([255 * (v == i) for v in range(256)]).reduce(UP).tobytes() for i in used]
        picture = Image.new("RGBA", self.size)
        picture.putdata([PALETTE[NAMES[most]] + (255 * (most > 0),)
                         for most in (used[cell.index(max(cell))] for cell in zip(*shares))])
        return picture


def save(name, *frames, folder="art"):
    """The frames side by side."""
    width, height = frames[0].size
    strip = Image.new("RGBA", (width * len(frames), height))
    for i, frame in enumerate(frames):
        strip.paste(frame.pixels(), (i * width, 0))
    for project in (HERE, STARTER):
        os.makedirs(os.path.join(project, folder), exist_ok=True)
        strip.save(os.path.join(project, folder, name + ".png"))


# ---- The painted cloth behind the stage: 512 wide, since it scrolls slower than the stage ----

def backdrop():
    a = Art(512, 192)
    a.box(0, 0, 512, 192, "night")
    a.oval(180, 60, 150, 92, "dusk")
    a.oval(180, 56, 92, 58, "plum")
    a.box(179.4, 0, 180.6, 30, "sand")                           # the moon on its string
    a.oval(180, 50, 21, 21, "cream")
    a.oval(180, 50, 18.6, 18.6, "lamp")
    a.oval(189, 45, 15.5, 15.5, "plum")
    for x, y in ((40, 34), (92, 62), (128, 24), (250, 30), (286, 66), (330, 26), (372, 54), (418, 30), (470, 60)):
        a.box(x - 0.4, 0, x + 0.4, y, "plum")                    # stars on strings
        a.poly([(x + math.sin(k * math.pi / 5) * (6 if k % 2 == 0 else 2.6),
                 y + 5 - math.cos(k * math.pi / 5) * (6 if k % 2 == 0 else 2.6)) for k in range(10)], "lamp")
    for x, rx, ry in ((-10, 80, 74), (120, 90, 58), (250, 84, 78), (380, 92, 60), (510, 80, 72)):
        a.oval(x, 172, rx, ry, "sand")
        a.oval(x, 173.6, rx - 1, ry, "pine")
    for x, rx, ry in ((50, 70, 40), (180, 76, 46), (318, 74, 42), (446, 76, 48)):
        a.oval(x, 180, rx, ry, "sand")
        a.oval(x, 181.6, rx - 1, ry, "teal")
    return a


# ---- Backstage: the bottom screen ----

def small_cloud(a, x, y, s=1.0):
    for dx, dy, r in ((-9, 2, 5), (-2, -1, 7), (7, 1, 5.6)):
        a.oval(x + dx * s, y + dy * s, r * s, r * s, "white")
    a.box(x - 14 * s, y + 1 * s, x + 13 * s, y + 7 * s, "white", 3 * s)
    a.box(x - 11 * s, y + 5 * s, x + 10 * s, y + 7 * s, "cloth", 1)


def small_gate(a, x, y):
    a.box(x - 12, y - 13, x + 12, y + 13, "stone")
    for i in (-12, -4, 4):
        a.box(x + i, y - 17, x + i + 6, y - 12, "stone")
    a.box(x - 7, y - 5, x + 7, y + 13, "ink")
    a.oval(x, y - 5, 7, 5, "ink")
    for i in (-5, -0.8, 3.4):
        a.box(x + i, y - 8, x + i + 1.6, y + 13, "honey")
    a.box(x - 7, y + 1, x + 7, y + 2.6, "honey")


def sign(a, x, y, w, h):
    a.box(x - w / 2, y - h / 2, x + w / 2, y + h / 2, "honey", 2)
    a.box(x - w / 2 + 2, y - h / 2 + 2, x + w / 2 - 2, y + h / 2 - 2, "dusk", 1)


def backstage():
    a = Art(256, 192)
    a.box(0, 0, 256, 192, "plank")
    for x in range(0, 256, 32):
        a.box(x, 0, x + 1, 192, "ink")
        a.box(x + 9 + x % 5, 30 + x % 90, x + 13 + x % 5, 32 + x % 90, "beam")      # knots
    a.box(0, 0, 256, 10, "beam")
    a.box(0, 9, 256, 10, "ink")
    a.box(0, 180, 256, 192, "beam")
    a.box(0, 180, 256, 181, "ink")
    a.box(20, 40, 140, 160, "wood", 6)                           # the board the wheel is on
    a.box(22, 42, 138, 158, "beam", 5)
    for x in (28, 132):
        for y in (48, 152):
            a.oval(x, y, 2, 2, "honey")
    for k in range(9):                                           # which way to turn it
        t = math.radians(-60 + k * 15)
        a.oval(80 + math.sin(t) * 47, 100 - math.cos(t) * 47, 1.6, 1.6, "sand")
    t = math.radians(74)
    x, y = 80 + math.sin(t) * 47, 100 - math.cos(t) * 47
    a.poly([(x - 6, y - 2), (x + 6, y - 5), (x + 2.4, y + 7)], "sand")
    sign(a, 80, 25, 46, 26)
    small_cloud(a, 80, 24)
    a.box(190, 10, 226, 180, "beam")                             # the slot the rope runs in
    a.box(194, 10, 222, 180, "ink")
    sign(a, 162, 92, 40, 46)
    small_gate(a, 162, 94)
    a.box(238.6, 72, 241.4, 128, "sand")                         # which way to pull it
    a.poly([(233, 126), (247, 126), (240, 138)], "sand")
    return a


def wheel():
    a = Art(64, 64)
    a.oval(32, 32, 26, 26, "oak")
    a.oval(32, 31.4, 25, 25, "lamp")
    a.oval(32, 32, 19.6, 19.6, "clear")
    for k in range(4):
        t = k * math.pi / 4
        a.limb([(32 - math.cos(t) * 21, 32 - math.sin(t) * 21), (32 + math.cos(t) * 21, 32 + math.sin(t) * 21)],
               1.7, 1.7, "honey")
    a.oval(32, 32, 6, 6, "oak")
    a.oval(32, 31.5, 4, 4, "lamp")
    a.oval(32, 9, 7.4, 7.4, "brick")                             # the knob
    a.oval(31.4, 8.2, 6, 6, "coral")
    a.oval(29.6, 6.2, 1.8, 1.6, "cream")
    return a


def rope():
    a = Art(16, 64)
    a.box(5, 0, 11, 64, "sand")
    for y in range(-4, 68, 8):
        a.poly([(5, y + 4), (11, y), (11, y + 2.6), (5, y + 6.6)], "honey")
    return a


def handle():
    a = Art(32, 32)
    a.box(13, 0, 19, 14, "sand")
    a.oval(16, 12, 5, 4, "honey")
    a.box(2, 14, 30, 27, "brick", 5)
    a.box(2, 13, 30, 24, "coral", 5)
    a.box(6, 15, 20, 17, "sand", 1)
    return a


# ---- The scenery ----

def cloud():
    """64x32. The actor stands on y 4."""
    a = Art(64, 32)
    for x, y, r in ((12, 17, 9), (26, 19, 11), (42, 18, 11), (54, 17, 8)):
        a.oval(x, y, r, r - 1, "cloth")
        a.oval(x, y - 2, r - 0.6, r - 2, "white")
    a.box(3, 4, 61, 18, "white", 6)
    a.oval(20, 15, 3, 1.4, "cloth")
    a.oval(44, 17, 3.6, 1.4, "cloth")
    return a


def strings():
    a = Art(64, 64)
    for x in (13, 50):
        a.box(x, 0, x + 1, 64, "sand")
    return a


def gate():
    a = Art(32, 64)
    for x in (1, 8.6, 16.2, 24.4):
        a.box(x, 0, x + 6, 60, "oak")
        a.box(x, 0, x + 3.4, 60, "honey")
        a.poly([(x, 60), (x + 6, 60), (x + 3, 64)], "oak")
    for y in (8, 28, 48):
        a.box(0, y, 32, y + 5, "wood")
        for x in (4, 12, 19, 27):
            a.oval(x, y + 2.4, 1.1, 1.1, "lamp")
    return a


def light(part):
    """The spotlight's beam, 192 high, in three parts of 64x64 from the top down."""
    a = Art(64, 64)
    top, foot = part * 64, min(part * 64 + 64, 188)
    for colour, at_top, at_foot in (("lamp", 7, 22), ("cream", 3, 14)):
        r0, r1 = (at_top + (at_foot - at_top) * y / 188 for y in (top, foot))
        a.poly([(32 - r0, 0), (32 + r0, 0), (32 + r1, foot - top), (32 - r1, foot - top)], colour)
    if part == 2:
        a.oval(32, 59.6, 30, 4.6, "lamp")
        a.oval(32, 59.6, 20, 3, "cream")
    return a


# ---- The actor, a knight with a paper bag for a helmet: 32x32, facing right, feet on y 30 ----

def actor(near, far, lift=0, cape=0, air=False):
    """near, far: how far forward each foot is. lift: how much the body rises. cape: how far it flies out behind."""
    a = Art(32, 32)
    y = -lift
    a.poly([(12, 14.6 + y), (17, 14.6 + y), (15, 25 + y - cape * 0.4), (7 - cape, 26 + y - cape)], "brick")
    a.poly([(12, 14.6 + y), (15, 14.6 + y), (11 - cape * 0.6, 26 + y - cape * 0.8), (7 - cape, 26 + y - cape)], "coral")
    for foot, colour, boot, raised in ((far, "slate", "ink", air), (near, "stone", "wood", False)):
        fy = 28.6 - (2.6 if raised else max(0, -foot) * 0.35)
        a.limb([(16, 22 + y), (16 + foot * 0.6, 25.4 + y / 2), (16 + foot, fy - 1)], 2.2, 1.9, colour)
        a.oval(17 + foot, fy, 2.9, 1.6, boot)
    a.box(12, 14 + y, 20.4, 23 + y, "chalk", 2.4)                # a cardboard breastplate
    a.box(17.6, 14.6 + y, 20.4, 22.6 + y, "stone", 1.4)
    a.box(12, 20.4 + y, 20.4, 22 + y, "wood")
    a.limb([(20.4, 20 + y), (28.4, 13.4 + y)], 1.2, 0.9, "honey")  # the wooden sword
    a.limb([(20, 16.6 + y), (23.4, 20.8 + y)], 0.9, 0.9, "oak")
    a.limb([(15, 16.4 + y), (17.4, 19.4 + y), (20.6, 19.6 + y)], 1.6, 1.4, "chalk")
    a.oval(21, 19.6 + y, 1.6, 1.6, "sand")
    a.poly([(10, 4 + y), (12, 2.6 + y), (14, 4 + y), (16, 2.6 + y), (18, 4 + y), (20, 2.6 + y), (22, 4 + y),
            (22.4, 14.6 + y), (10, 14.6 + y)], "honey")          # the bag
    a.poly([(12.6, 4 + y), (14, 4 + y), (16, 2.6 + y), (18, 4 + y), (20, 2.6 + y), (22, 4 + y), (22.4, 14.6 + y),
            (12.6, 14.6 + y)], "sand")
    a.box(15, 7.6 + y, 22.4, 10.8 + y, "ink", 1)                 # its slot, and the eyes in it
    a.box(16.6, 8.4 + y, 18, 10 + y, "white")
    a.box(20, 8.4 + y, 21.4, 10 + y, "white")
    return a


# ---- The tiles, 16x16 each ----

def on_tile(a, index, draw):
    """Draws with the tile's own coordinates, and nothing outside it."""
    tile = Art(16, 16)
    draw(tile)
    a.image.paste(tile.image, (index % 8 * 16 * UP, index // 8 * 16 * UP))


BOARD, UNDER, TOWER, TOWER_FOOT, CURTAIN, CURTAIN_HEM, HOLE, HOLE_TOP = range(8)
HILL, ROCK = 8, 16      # each: top left, top, top right, left, middle, right


def tiles():
    a = Art(128, 48)

    def board(t):
        t.box(0, 0, 16, 16, "oak")
        t.box(0, 0, 16, 5, "honey")
        t.box(0, 0, 16, 1, "sand")
        t.box(15, 1, 16, 5, "oak")
        t.box(0, 5, 16, 6, "wood")
        t.box(7, 7, 8, 16, "wood")
        t.box(15, 7, 16, 16, "wood")

    def under(t):
        t.box(0, 0, 16, 16, "oak")
        t.box(7, 0, 8, 16, "wood")
        t.box(15, 0, 16, 16, "wood")
        t.box(0, 10, 16, 16, "wood")
        t.box(0, 9, 16, 10, "honey")

    def tower(foot):
        def draw(t):
            t.box(0, 0, 16, 16, "slate")
            for y, xs in ((0, (0, 8)), (4, (-4, 4, 12)), (8, (0, 8)), (12, (-4, 4, 12))):
                for x in xs:
                    t.box(max(x, 0), y, min(x + 7, 16), y + 3, "stone")
            if foot:
                t.box(0, 12, 16, 16, "chalk")
                t.box(0, 15, 16, 16, "cream")
        return draw

    def curtain(hem):
        def draw(t):
            t.box(0, 0, 16, 16, "brick")
            for x in (0, 8):
                t.box(x, 0, x + 2, 16, "wine")
                t.box(x + 4, 0, x + 6, 16, "coral")
            if hem:
                t.box(0, 11, 16, 14, "lamp")
                t.box(0, 14, 16, 16, "honey")
        return draw

    on_tile(a, BOARD, board)
    on_tile(a, UNDER, under)
    on_tile(a, TOWER, tower(False))
    on_tile(a, TOWER_FOOT, tower(True))
    on_tile(a, CURTAIN, curtain(False))
    on_tile(a, CURTAIN_HEM, curtain(True))
    on_tile(a, HOLE, lambda t: t.box(0, 0, 16, 16, "ink"))

    def hole_top(t):
        t.box(0, 0, 16, 16, "ink")
        t.box(0, 0, 16, 2, "wood")                               # the far edge of the boards

    on_tile(a, HOLE_TOP, hole_top)

    def cutout(first, face, light_, marks):
        for i in range(6):
            left, right, top = i % 3 == 0, i % 3 == 2, i < 3

            def draw(t):
                t.box(0, 0, 16, 16, face)
                marks(t, top)
                if top:
                    t.box(0, 0, 16, 4, light_)
                    t.box(0, 0, 16, 1.6, "cream")
                if left:
                    t.box(0, 0, 1.6, 16, "cream")
                if right:
                    t.box(14.4, 0, 16, 16, "cream")
            on_tile(a, first + i, draw)

    def grass(t, top):
        for x, y in ((4, 7), (11, 11)):
            t.poly([(x - 2, y + 3), (x - 1, y), (x, y + 2), (x + 1.4, y - 1), (x + 2.4, y + 3)], "leaf")

    def cracks(t, top):
        t.box(3, 7, 11, 8, "stone")
        t.box(10, 8, 11, 12, "stone")
        t.box(5, 13, 13, 14, "stone")

    cutout(HILL, "moss", "leaf", grass)
    cutout(ROCK, "slate", "chalk", cracks)
    save("tiles", a, folder="maps")


# ---- The map ----

W, H, FLOOR = 48, 12, 10  # in tiles of 16 pixels: three screens wide


def cutout_tile(first, x, y, left, right, top):
    return first + (0 if x == left else 2 if x == right else 1) + (0 if y == top else 3)


def tile(x, y):
    """The tile at a cell, or None."""
    if y >= FLOOR:
        if 12 <= x <= 14:
            return HOLE_TOP if y == FLOOR else HOLE              # the open trapdoor: nothing solid
        return BOARD if y == FLOOR else UNDER
    if x in (0, W - 1):
        return CURTAIN_HEM if y == FLOOR - 1 else CURTAIN        # the ends of the stage
    if 6 <= x <= 8 and y >= 8:
        return cutout_tile(HILL, x, y, 6, 8, 8)
    if 22 <= x <= 27 and y >= 4:
        return cutout_tile(ROCK, x, y, 22, 27, 4)
    if 35 <= x <= 36 and y <= 5:
        return TOWER_FOOT if y == 5 else TOWER                   # over the gate
    return None


def write(name, what, project=HERE):
    with open(os.path.join(project, "maps", name), "w", encoding="utf-8", newline="\n") as f:
        json.dump(what, f, indent=1)
        f.write("\n")


def stage():
    cells = [tile(x, y) for y in range(H) for x in range(W)]
    solid = sorted(set(cells) - {None, HOLE, HOLE_TOP})
    shape = [{"id": 1, "x": 0, "y": 0, "width": 16, "height": 16, "name": "", "rotation": 0, "type": "", "visible": True}]
    group = {"draworder": "index", "name": "", "objects": shape, "opacity": 1, "type": "objectgroup", "visible": True,
             "x": 0, "y": 0}
    # The reader marks the two board tiles as solid, so the starter's tile set lacks their shapes.
    for project, marked in ((HERE, solid), (STARTER, [i for i in solid if i not in (BOARD, UNDER)])):
        write("tiles.tsj", {"columns": 8, "image": "tiles.png", "imageheight": 48, "imagewidth": 128, "margin": 0,
                            "name": "tiles", "spacing": 0, "tilecount": 24, "tileheight": 16, "tilewidth": 16,
                            "type": "tileset", "version": "1.10",
                            "tiles": [{"id": i, "objectgroup": group} for i in marked]}, project)
    layer = {"data": [0 if c is None else c + 1 for c in cells], "height": H, "width": W, "id": 1, "name": "Ground",
             "opacity": 1, "type": "tilelayer", "visible": True, "x": 0, "y": 0}
    write("stage.tmj", {"width": W, "height": H, "tilewidth": 16, "tileheight": 16, "infinite": False,
                        "layers": [layer], "nextlayerid": 2, "nextobjectid": 1, "orientation": "orthogonal",
                        "renderorder": "right-down", "tilesets": [{"firstgid": 1, "source": "tiles.tsj"}],
                        "type": "map", "version": "1.10"})


if __name__ == "__main__":
    save("backdrop", backdrop())
    save("backstage", backstage())
    save("wheel", wheel())
    save("rope", rope())
    save("handle", handle())
    save("cloud", cloud())
    save("strings", strings())
    save("gate", gate())
    save("light", light(0), light(1), light(2))
    save("actor", actor(0.6, -0.8), actor(4.4, -4, 0, 2.5), actor(0.6, 0, 1, 1.5), actor(-4, 4.4, 0, 2.5),
         actor(-2.6, 3.4, 1, 3.5, air=True))
    tiles()
    stage()
