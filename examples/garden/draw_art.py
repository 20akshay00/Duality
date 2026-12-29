"""Draws the garden's art and makes its map: python draw_art.py   (needs Pillow)

It draws the way Toy Theatre's script does, with that script's palette and shapes.
"""
import json
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tutorials", "toy_theatre"))
from draw_art import Art, actor, on_tile  # noqa: E402


def save(folder, name, rows):
    """Rows of drawings, one picture."""
    width, height = rows[0][0].size
    sheet = Image.new("RGBA", (width * len(rows[0]), height * len(rows)))
    for y, row in enumerate(rows):
        for x, drawing in enumerate(row):
            sheet.paste(drawing.pixels(), (x * width, y * height))
    os.makedirs(os.path.join(HERE, folder), exist_ok=True)
    sheet.save(os.path.join(HERE, folder, name + ".png"))


# ---- The knight from the front and from behind: 32x32, feet on y 30 like the one from the side ----

def legs(a, step):
    """step: 1 or -1, the foot that is in front; 0 stands."""
    for side in (-1, 1):
        raised = 2 if step == -side else 0
        a.box(16 + side * 2.8 - 2, 21, 16 + side * 2.8 + 2, 28 - raised, "stone" if side > 0 else "slate", 1)
        a.oval(16 + side * 3, 28.6 - raised, 2.7, 1.7, "wood")


def bag(a, y):
    points = [(9.6, 4), (11.7, 2.6), (13.8, 4), (16, 2.6), (18.2, 4), (20.3, 2.6), (22.4, 4), (22.4, 14.6), (9.6, 14.6)]
    a.poly([(x, v + y) for x, v in points], "sand")
    a.box(20.4, 4.4 + y, 22.4, 14.6 + y, "honey")


def front(step):
    a = Art(32, 32)
    y = -1 if step else 0
    a.poly([(11, 14 + y), (21, 14 + y), (24, 26 + y), (8, 26 + y)], "brick")      # the cape behind
    legs(a, step)
    a.box(11, 14 + y, 21, 23.4 + y, "chalk", 2.4)
    a.box(18, 14.6 + y, 21, 23 + y, "stone", 1.4)
    a.box(11, 20.4 + y, 21, 22 + y, "wood")
    a.limb([(23, 20 + y), (26, 11 + y)], 1.2, 0.9, "honey")                       # the wooden sword
    a.limb([(21, 19 + y), (25.4, 20.4 + y)], 0.9, 0.9, "oak")
    a.limb([(20.6, 16 + y), (23, 19.6 + y)], 1.6, 1.4, "chalk")
    a.limb([(11.4, 16 + y), (9.4, 19.8 + y + step)], 1.6, 1.4, "chalk")
    a.oval(9.2, 20.8 + y + step, 1.5, 1.5, "sand")
    bag(a, y)
    a.box(11.6, 7.6 + y, 20.4, 10.8 + y, "ink", 1)
    a.box(13, 8.4 + y, 14.4, 10 + y, "white")
    a.box(17.6, 8.4 + y, 19, 10 + y, "white")
    return a


def back(step):
    a = Art(32, 32)
    y = -1 if step else 0
    a.limb([(9, 20 + y), (6, 11 + y)], 1.2, 0.9, "honey")
    legs(a, step)
    a.limb([(11.4, 16 + y), (9, 19.6 + y)], 1.6, 1.4, "chalk")
    a.limb([(20.6, 16 + y), (22.6, 19.8 + y + step)], 1.6, 1.4, "chalk")
    a.poly([(11, 14 + y), (21, 14 + y), (23.6 + step, 26 + y), (8.4 + step, 26 + y)], "coral")
    a.poly([(18, 14 + y), (21, 14 + y), (23.6 + step, 26 + y), (19 + step, 26 + y)], "brick")
    bag(a, y)
    a.box(9.6, 12.4 + y, 22.4, 13.4 + y, "honey")
    return a


def tree():
    """64x64, the foot of its trunk on y 62."""
    a = Art(64, 64)
    a.limb([(32, 40), (32, 58)], 4, 5, "oak")
    a.limb([(30.4, 40), (30, 58)], 1.4, 1.6, "honey")
    a.oval(32, 60, 8, 2.4, "oak")
    for x, y, r in ((18, 32, 13), (46, 32, 13), (32, 36, 14), (24, 18, 13), (41, 18, 13)):
        a.oval(x, y + 2, r, r, "pine")
    for x, y, r in ((18, 31, 11), (46, 31, 11), (32, 34, 11), (24, 17, 11.6), (41, 17, 11.6)):
        a.oval(x, y, r, r, "moss")
    for x, y in ((20, 12), (37, 11), (14, 27), (42, 27), (29, 30), (28, 20)):
        a.oval(x, y, 4.4, 2.6, "leaf", -20)
    for x, y in ((24, 37), (48, 36), (38, 21), (17, 20)):
        a.oval(x, y, 2.2, 2.2, "coral")
    return a


# ---- The tiles, 16x16 each ----

GRASS, TUFTS, FLOWERS, PATH, HEDGE, HEDGE_FRONT, WATER, BANK = range(8)
SOLID = (HEDGE, HEDGE_FRONT, WATER, BANK)


def tiles():
    a = Art(128, 16)

    def grass(t):
        t.box(0, 0, 16, 16, "leaf")

    def tufts(t):
        grass(t)
        for x, y in ((4, 5), (11, 11)):
            t.poly([(x - 2, y + 3), (x - 1.4, y), (x, y + 2), (x + 1.4, y - 1), (x + 2.4, y + 3)], "moss")

    def flowers(t):
        grass(t)
        for x, y in ((4.5, 4.5), (11.5, 10.5)):
            t.oval(x, y, 2.6, 2.6, "cream")
            t.oval(x, y, 1.1, 1.1, "lamp")

    def path(t):
        t.box(0, 0, 16, 16, "sand")
        for x, y in ((3, 4), (11, 2), (7, 10), (13, 13)):
            t.box(x, y, x + 2, y + 1, "honey")

    def hedge(t):
        t.box(0, 0, 16, 16, "moss")
        for x, y in ((3, 3), (11, 5), (6, 10), (14, 13)):
            t.oval(x, y, 1.8, 1.2, "leaf")

    def hedge_front(t):
        t.box(0, 0, 16, 16, "pine")
        t.box(0, 0, 16, 3, "moss")
        for x in (2, 7, 12):
            t.oval(x + 1.6, 3, 2.4, 2.2, "moss")
        for x, y in ((4, 9), (12, 11)):
            t.oval(x, y, 1.8, 1.2, "moss")

    def water(t):
        t.box(0, 0, 16, 16, "teal")
        t.box(2, 5, 8, 6, "cloth")
        t.box(9, 12, 14, 13, "cloth")

    def bank(t):
        water(t)
        t.box(0, 0, 16, 5, "honey")
        t.box(0, 4, 16, 6, "oak")

    for i, draw in enumerate((grass, tufts, flowers, path, hedge, hedge_front, water, bank)):
        on_tile(a, i, draw)
    save("maps", "tiles", [[a]])


# ---- The map: 24x16 tiles, a screen and a half each way. A tile whose hedge ends below shows the hedge's front ----

GARDEN = """
########################
#......................#
#..,.......,....~~~~...#
#......*........~~~~.,.#
#..=========....~~~~...#
#..=.......=...........#
#..=..,....=....*......#
####################=..#
#..=.......=........=..#
#..=....*..=..,.....=..#
#..=.......==========..#
#..=...................#
#..====....*......,....#
#.....=................#
#.....=..,.......*.....#
########################
""".split()


def garden():
    rows = [list(row) for row in GARDEN]
    rows[7][3] = rows[7][11] = "="                               # the gaps in the hedge
    height, width = len(rows), len(rows[0])
    kinds = {".": GRASS, ",": TUFTS, "*": FLOWERS, "=": PATH}
    cells = []
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c == "#":
                cells.append(HEDGE if y == height - 1 or rows[y + 1][x] == "#" else HEDGE_FRONT)
            elif c == "~":
                cells.append(WATER if rows[y - 1][x] == "~" else BANK)
            else:
                cells.append(kinds[c])
    shape = [{"id": 1, "x": 0, "y": 0, "width": 16, "height": 16, "name": "", "rotation": 0, "type": "", "visible": True}]
    group = {"draworder": "index", "name": "", "objects": shape, "opacity": 1, "type": "objectgroup", "visible": True,
             "x": 0, "y": 0}
    write("tiles.tsj", {"columns": 8, "image": "tiles.png", "imageheight": 16, "imagewidth": 128, "margin": 0,
                        "name": "tiles", "spacing": 0, "tilecount": 8, "tileheight": 16, "tilewidth": 16,
                        "type": "tileset", "version": "1.10",
                        "tiles": [{"id": i, "objectgroup": group} for i in SOLID]})
    layer = {"data": [c + 1 for c in cells], "height": height, "width": width, "id": 1, "name": "Ground",
             "opacity": 1, "type": "tilelayer", "visible": True, "x": 0, "y": 0}
    write("garden.tmj", {"width": width, "height": height, "tilewidth": 16, "tileheight": 16, "infinite": False,
                         "layers": [layer], "nextlayerid": 2, "nextobjectid": 1, "orientation": "orthogonal",
                         "renderorder": "right-down", "tilesets": [{"firstgid": 1, "source": "tiles.tsj"}],
                         "type": "map", "version": "1.10"})


def write(name, what):
    with open(os.path.join(HERE, "maps", name), "w", encoding="utf-8", newline="\n") as f:
        json.dump(what, f, indent=1)
        f.write("\n")


if __name__ == "__main__":
    save("art", "knight", [[front(0), front(1), front(-1)], [back(0), back(1), back(-1)],
                           [actor(0.6, -0.8), actor(4.4, -4, 0, 2.5), actor(-4, 4.4, 0, 2.5)]])
    save("art", "tree", [[tree()]])
    tiles()
    garden()
