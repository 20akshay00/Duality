"""Draws Falling Catch's art: python draw_art.py   (needs Pillow)

Everything is flat shapes in the one palette below, drawn at 8 times the size. Each pixel then takes the
colour that covers most of it, never a blend, so backgrounds and sprites get the same crisp edges.
"""
import math
import os

from PIL import Image, ImageDraw

UP = 8
HERE = os.path.dirname(os.path.abspath(__file__))
OUTPUTS = [os.path.join(HERE, "art"), os.path.join(HERE, "..", "falling_catch_start", "art")]

PALETTE = {
    "clear": (0, 0, 0),
    "ink": (33, 25, 49),        # the cat, the darkest shadows
    "fur": (66, 49, 82),        # light on dark fur
    "night": (41, 41, 82),      # the wall away from the lamp
    "dusk": (57, 57, 107),
    "plum": (90, 74, 123),      # the wall in the lamp's outer light
    "rose": (140, 99, 132),     # the wall near the lamp
    "wood": (90, 57, 66),
    "oak": (140, 90, 82),
    "honey": (198, 140, 99),    # lit wood
    "cream": (255, 239, 206),
    "sand": (222, 189, 165),    # shade on cream
    "lamp": (255, 206, 107),
    "coral": (231, 107, 90),
    "brick": (173, 66, 82),     # shade on coral
    "teal": (82, 165, 165),
    "pine": (49, 107, 123),     # shade on teal
    "leaf": (123, 181, 90),     # only the cactus is green
    "moss": (66, 123, 82),
    "blush": (247, 165, 156),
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


def save(name, *frames, pad=0):
    """The frames side by side, each with `pad` clear pixels on its left and right."""
    width, height = frames[0].size
    width += pad * 2
    strip = Image.new("RGBA", (width * len(frames), height))
    for i, frame in enumerate(frames):
        strip.paste(frame.pixels(), (i * width + pad, 0))
    for folder in OUTPUTS:
        strip.save(os.path.join(folder, name + ".png"))


# ---- The cat: 64x64, facing right, feet on y 62 ----

def cat_head(a, x, y, eyes, ears=0):
    for side in (-1, 1):
        a.poly([(x + side * 13, y - 3), (x + side * (12 + ears), y - 18 + ears), (x + side * 2, y - 9)], "ink")
        a.poly([(x + side * 11, y - 6), (x + side * (10.6 + ears), y - 14 + ears), (x + side * 5, y - 8)], "blush")
    a.oval(x, y, 14.5, 11.5, "ink")
    a.oval(x + 1, y + 6, 6.5, 4.6, "cream")
    a.poly([(x - 1.2, y + 3), (x + 3.2, y + 3), (x + 1, y + 5.4)], "coral")
    a.box(x + 0.5, y + 5, x + 1.5, y + 8, "fur")
    for side in (-1, 1):
        ex = x + 1 + side * 6.5
        if eyes == "shut":
            a.box(ex - 3, y - 0.5, ex + 3, y + 1, "lamp")
            continue
        a.oval(ex, y - 1, 3.8, 4.2 if eyes == "wide" else 3.6, "lamp")
        a.oval(ex + (0 if eyes == "wide" else 0.8), y - 1, 2.4 if eyes == "wide" else 1.3, 3.2, "ink")
        if eyes == "wide":
            a.box(ex - 2, y - 4, ex, y - 2, "cream")
        if eyes == "smug":                   # half-closed lids
            a.box(ex - 4.2, y - 6, ex + 4.2, y - 2, "ink")
            a.box(ex - 3.6, y - 2, ex + 3.6, y - 1, "fur")


def cat_walk(step):
    a = Art(64, 64)
    a.limb([(13, 42), (5, 34), (6, 22), (11 + step, 15)], 3.2, 2.4, "ink")
    for x, swing, far in ((17, -step, True), (39, step, True), (13, step, False), (35, -step, False)):
        colour = "fur" if far else "ink"
        a.limb([(x + 2, 46), (x + 2 + swing * 2.5, 58)], 4, 3, colour)
        a.oval(x + 3 + swing * 2.5, 60, 4, 2.4, "sand" if far else "cream")
    a.oval(26, 43, 18, 9.5, "ink")
    a.oval(25, 37.5, 11, 2, "fur")
    cat_head(a, 45, 30 + abs(step) * 0.5, "ahead")
    return a


def cat_sit(paw, eyes, lean=0):
    a = Art(64, 64)
    a.limb([(14, 58), (4, 57), (3, 47), (9, 43)], 3.4, 2.4, "ink")
    a.oval(21, 50, 13, 12.4, "ink")
    a.oval(25 + lean / 2, 42, 10, 15, "ink")
    a.oval(17, 51, 6, 6.5, "fur")
    a.oval(17.8, 52, 5.6, 6, "ink")
    a.oval(30 + lean / 2, 44, 5.5, 9, "cream")
    a.limb([(27, 48), (28, 58)], 3.6, 3.2, "ink")
    a.oval(30, 60, 4.6, 2.4, "cream")
    a.oval(18, 60.2, 6, 2.2, "cream")
    if paw is None:
        a.limb([(34, 48), (35, 58)], 3.4, 3.2, "ink")
        a.oval(37, 60, 4.6, 2.4, "cream")
    else:
        a.limb([(31 + lean, 43), (38 + lean, 44), paw], 3.8, 3.2, "ink")
        a.oval(paw[0] + 1.5, paw[1], 4, 3.4, "cream")
    cat_head(a, 29 + lean, 24, eyes, 2 if eyes == "smug" else 0)
    return a


# ---- What falls: 32x32, standing on y 29 ----

def cup():
    a = Art(32, 32)
    a.oval(24, 19, 5, 5, "sand")
    a.oval(24, 19, 2.6, 2.6, "clear")
    a.poly([(6, 12), (25, 12), (22, 25), (18, 27.5), (13, 27.5), (9, 25)], "cream")
    a.poly([(20, 12), (25, 12), (22, 25), (18, 27.5), (17, 27.5)], "sand")
    a.box(6.7, 16, 24.3, 19, "coral")
    a.oval(15.5, 12, 9.5, 2.4, "oak")
    a.box(7, 27, 24, 29, "cream", 1)
    return a


def vase():
    a = Art(32, 32)
    a.oval(16, 20, 9, 8.6, "teal")
    a.poly([(12, 5), (20, 5), (19, 13), (13, 13)], "teal")
    a.poly([(17.5, 5), (20, 5), (19, 12), (25, 20), (21, 27), (17, 28.5), (21, 20)], "pine")
    a.box(10, 3, 22, 6, "cream", 1.5)
    a.box(8.2, 17, 23.8, 19, "cream")
    a.box(11, 27, 21, 29, "pine")
    return a


def clock():
    a = Art(32, 32)
    for side in (-1, 1):
        a.limb([(16 + side * 5, 23), (16 + side * 8, 28)], 1.6, 1.4, "wood")
        a.oval(16 + side * 7, 6, 4.4, 3.2, "lamp", side * 35)
    a.oval(16, 17, 11, 11, "brick")
    a.oval(15.3, 16.4, 10.2, 10.2, "coral")
    a.oval(16, 17, 7.4, 7.4, "cream")
    a.limb([(16, 17), (16, 12.4)], 0.8, 0.8, "ink")
    a.limb([(16, 17), (19.4, 18.6)], 0.8, 0.8, "ink")
    return a


def cactus():
    a = Art(32, 32)
    a.limb([(16, 15), (7, 14), (6.5, 9)], 2.7, 2.7, "leaf")
    a.limb([(16, 17), (25, 14.5), (25.5, 10)], 2.7, 2.7, "moss")
    a.limb([(16, 20), (16, 8)], 5.6, 5.4, "leaf")
    a.limb([(19.2, 20), (19.2, 8)], 2.3, 2, "moss")
    for x, y in ((13, 8), (16, 12), (12.5, 15), (16.5, 18)):
        a.box(x, y, x + 1, y + 2, "cream")
    a.oval(15.5, 3, 4, 2.4, "blush")
    a.oval(15.5, 3, 1.4, 1.3, "lamp")
    a.poly([(8.5, 21), (23.5, 21), (21.5, 29), (10.5, 29)], "honey")
    a.poly([(18.5, 21), (23.5, 21), (21.5, 29), (17.5, 29)], "oak")
    a.box(7, 19, 25, 22.4, "honey", 1)
    return a


# ---- The same things in pieces, on the floor ----

def pieces(shards, chips):
    """Shards are (x, width, height, lean, colour), standing on y 29; chips are (x, y, colour)."""
    a = Art(32, 32)
    for x, wide, high, lean, colour in shards:
        a.poly([(x - wide / 2, 29), (x + lean, 29 - high), (x + wide / 2, 29)], colour)
    for x, y, colour in chips:
        a.box(x, y, x + 2, y + 2, colour)
    return a


def broken_cup():
    a = pieces([(7, 8, 6, -2, "cream"), (24, 9, 7, 3, "sand"), (16, 11, 9, 1, "cream")],
               [(2, 25, "cream"), (28, 20, "cream"), (11, 16, "coral")])
    a.box(13, 25, 19.6, 27, "coral")
    return a


def broken_vase():
    return pieces([(7, 9, 8, -3, "teal"), (25, 8, 6, 2, "pine"), (16, 11, 11, 2, "teal"), (12, 6, 4, 0, "cream")],
                  [(2, 23, "teal"), (28, 19, "teal"), (20, 14, "cream")])


def broken_clock():
    a = pieces([(24, 9, 7, 3, "brick"), (6, 7, 5, -2, "coral")], [(2, 21, "lamp"), (27, 18, "coral"), (20, 13, "ink")])
    a.oval(14, 23, 8, 6, "coral")
    a.oval(14, 22, 5.6, 4, "cream")
    a.limb([(14, 22), (11, 20)], 0.7, 0.7, "ink")
    a.oval(26, 27, 3, 2, "lamp")
    return a


def broken_cactus():
    a = pieces([(6, 9, 7, -2, "honey"), (26, 9, 8, 2, "oak")], [(1, 22, "honey"), (29, 18, "oak")])
    a.oval(16, 28, 11, 3, "wood")
    a.limb([(14, 25), (13, 21), (16, 18)], 5, 4.6, "leaf")
    a.limb([(20, 25), (25, 20)], 2.4, 2.4, "moss")
    for x, y in ((11, 20), (15, 17), (15, 23)):
        a.box(x, y, x + 1, y + 2, "cream")
    a.oval(18, 13, 3.4, 2.2, "blush")
    return a


# ---- The mouse under its cushion: 48x32 ----

def mouse(step):
    a = Art(48, 32)
    for x, swing in ((19, step), (29, -step)):
        a.oval(x, 29.6 - max(0, swing), 3.6, 2, "blush")
    a.limb([(33, 26), (40, 28), (44, 24)], 1.1, 0.8, "blush")
    a.oval(24, 23, 10.5, 7.5, "sand")
    a.oval(24, 26, 6.5, 3.8, "cream")
    for side in (-1, 1):
        a.oval(24 + side * 11, 17.5, 5, 4.8, "sand")
        a.oval(24 + side * 11, 17.8, 3, 3, "blush")
        a.oval(24 + side * 4.6, 21.6, 1.5, 1.8, "ink")
    a.oval(24, 24.4, 1.6, 1.2, "coral")
    a.box(4, 3, 44, 16, "honey", 5)          # the cushion: fat, with pinched corners and a button
    for x in (4.5, 43.5):
        for y in (3.6, 15):
            a.oval(x, y, 2.2, 1.8, "coral")
    a.oval(24, 5, 15, 3.4, "lamp")
    a.box(5, 3, 43, 12.4, "lamp", 4)
    a.oval(24, 8, 2, 1.6, "coral")
    a.box(17, 7.5, 21, 8.5, "honey")
    a.box(27, 7.5, 31, 8.5, "honey")
    return a


# ---- The room: one wall across both screens ----

def wall(a, lamp_y, bottom):
    a.box(0, 0, 256, bottom, "night")
    for rx, ry, colour in ((150, 128, "dusk"), (104, 88, "plum"), (62, 54, "rose")):
        a.oval(128, lamp_y, rx, ry, colour)


def picture(a, x, y, w, h):
    a.box(x, y, x + w, y + h, "oak", 1)
    a.box(x + 3, y + 3, x + w - 3, y + h - 3, "sand")


def top():
    a = Art(256, 192)
    wall(a, 40, 192)
    picture(a, 30, 34, 40, 30)
    a.oval(48, 49, 9, 5, "teal")
    a.poly([(56, 49), (63, 44), (63, 54)], "teal")
    a.oval(43, 48, 1, 1, "ink")
    picture(a, 192, 28, 30, 38)
    a.oval(207, 50, 7, 6.5, "plum")
    for side in (-1, 1):
        a.oval(207 + side * 6.5, 42.5, 3.8, 3.8, "plum")
        a.oval(207 + side * 2.8, 49, 1, 1.2, "ink")
    a.oval(207, 52.4, 1.3, 1, "coral")
    a.box(127, 0, 129, 22, "ink")
    a.oval(128, 42, 8, 7, "cream")
    a.poly([(119, 20), (137, 20), (152, 42), (104, 42)], "coral")
    a.poly([(131, 20), (137, 20), (152, 42), (140, 42)], "brick")
    a.box(103, 40, 153, 43, "lamp", 1)
    a.box(0, 158, 256, 192, "night")         # the shelf keeps the light off the wall below
    for x in (44, 212):                      # brackets
        a.poly([(x - 3, 160), (x + 3, 160), (x + 3, 176), (x - 3, 172)], "wood")
    a.box(0, 158, 256, 164, "ink")
    a.box(0, 150, 256, 154, "honey")
    a.box(0, 154, 256, 160, "oak")
    return a


def bottom():
    a = Art(256, 192)
    a.box(0, 0, 256, 192, "night")
    a.oval(56, 66, 92, 76, "dusk")           # moonlight
    a.box(24, 30, 88, 102, "wood", 2)        # the window
    a.box(28, 34, 84, 98, "ink")
    a.oval(68, 52, 9, 9, "cream")
    a.oval(64, 49, 8, 8, "ink")
    for x, y in ((38, 44), (46, 62), (72, 78), (35, 84), (60, 88)):
        a.box(x, y, x + 1, y + 1, "sand")
    a.box(54, 34, 58, 98, "wood")
    a.box(28, 64, 84, 67, "wood")
    a.box(20, 100, 92, 105, "oak", 1)
    a.box(0, 118, 256, 130, "plum")          # the skirting board, with the mouse's door
    a.box(0, 118, 256, 120, "rose")
    a.oval(120, 124, 9, 11, "wood")
    a.box(111, 124, 129, 130, "wood")
    a.oval(120, 125, 6.5, 8.5, "ink")
    a.box(113.5, 125, 126.5, 130, "ink")
    a.box(0, 130, 256, 192, "wood")          # the floor
    for y in (142, 157, 175):
        a.box(0, y, 256, y + 1, "ink")
    a.box(172, 66, 236, 128, "dusk", 14)     # the armchair
    a.box(180, 74, 228, 112, "plum", 8)
    a.box(176, 104, 232, 120, "dusk", 4)
    a.box(162, 92, 184, 134, "dusk", 8)
    a.box(224, 92, 246, 134, "dusk", 8)
    a.box(166, 95, 180, 99, "plum", 2)
    a.box(228, 95, 242, 99, "plum", 2)
    for x in (168, 234):
        a.box(x, 133, x + 6, 139, "ink")
    a.oval(128, 169, 116, 15, "brick")       # the rug the mouse runs on
    a.oval(128, 169, 108, 12.4, "blush")
    a.oval(128, 169, 105, 11.4, "brick")
    return a


save("shelf", top())
save("room", bottom())
save("cat", cat_walk(-1), cat_walk(1), cat_sit(None, "ahead"), cat_sit((46, 40), "wide"), cat_sit((57, 43), "smug", 4))
save("crockery", cup(), vase(), clock(), broken_cup(), broken_vase(), broken_clock())
save("cactus", cactus(), broken_cactus())
save("mouse", mouse(-1), mouse(1), pad=8)  # a frame is 8, 16, 32 or 64 pixels a side
