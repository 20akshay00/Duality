"""Writes the delve scene's map into maps/ (python make_delve_map.py; no packages needed).

A mine of 160x120 tiles, large enough to be read from the card in chunks, with its tile set delve_tiles.tsj and
picture delve_tiles.png. The tile set has a row of 8 tiles for each of three layers of ground, which source/delve.h
relies on: 0 to 3 earth, 4 earth with gold, 5 hard rock, 6 the wall behind dug ground, 7 the same in the shadow of
what is above it. The fourth row has grass (0) and bedrock (1). Custom data says how many blows a tile takes ("hits",
-1: it can't be dug) and the gold in it ("gold").
"""
import json
import math
import os
import random

from make_art import CLEAR, mix, rgb, write_png

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, "maps")
SIZE, TILE_COLUMNS, TILE_ROWS = 16, 8, 4
COLUMNS, ROWS = 160, 120
EARTH, GOLD, HARD, DUG, DUG_SHADED = 0, 4, 5, 6, 7
GRASS, BEDROCK = 24, 25

# For each layer of ground: dark, middle, light.
GROUND = [((74, 46, 34), (112, 72, 46), (150, 102, 64)),
          ((78, 36, 38), (122, 58, 48), (164, 88, 62)),
          ((34, 40, 66), (54, 64, 96), (84, 100, 134))]
STONE = ((58, 58, 70), (98, 98, 110), (146, 146, 154))
NUGGET = ((150, 92, 20), (232, 176, 48), (255, 240, 160))
LEAF = ((30, 84, 44), (62, 136, 56), (128, 196, 84))


def smooth_noise(seed, cells):
    """Noise over one tile that continues across its edges, so any tile fits beside any other."""
    r = random.Random(seed)
    grid = [[r.random() for _ in range(cells)] for _ in range(cells)]

    def at(x, y):
        u, v = x * cells / SIZE, y * cells / SIZE
        i, j = int(u), int(v)
        fu, fv = u - i, v - j
        fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
        g = lambda a, b: grid[b % cells][a % cells]
        return ((g(i, j) * (1 - fu) + g(i + 1, j) * fu) * (1 - fv) +
                (g(i, j + 1) * (1 - fu) + g(i + 1, j + 1) * fu) * fv)
    return at


COARSE, FINE = smooth_noise(3, 4), smooth_noise(8, 8)


def shade(tones, t):
    t = min(max(t, 0.0), 1.0)
    return mix(tones[0], tones[1], t * 2) if t < 0.5 else mix(tones[1], tones[2], t * 2 - 1)


def ground_shade(x, y):
    return 0.2 + 0.4 * COARSE(x, y) + 0.3 * FINE(x, y)


def stones(seed, count, small, large):
    """Round stones that stay inside the tile: (x, y, radius)."""
    r, placed = random.Random(seed), []
    while len(placed) < count:
        radius = r.uniform(small, large)
        x, y = r.uniform(radius + 1, SIZE - radius - 1), r.uniform(radius + 1, SIZE - radius - 1)
        if all((x - a) ** 2 + (y - b) ** 2 > (radius + c + 1) ** 2 for a, b, c in placed):
            placed.append((x, y, radius))
    return placed


def lit_stone(placed, tones, x, y):
    """A stone's pixel, lit from the upper left, with a shadow below it; None beside the stones."""
    for cx, cy, r in placed:
        dx, dy = x + 0.5 - cx, y + 0.5 - cy
        d = math.hypot(dx, dy)
        if d <= r:
            return shade(tones, 0.55 - 0.45 * (dx + dy) / (r * 1.4))
    for cx, cy, r in placed:
        if math.hypot(x + 0.5 - cx - 0.7, y + 0.5 - cy - 1) <= r:
            return tones[0] + (255,)
    return None


PEBBLES = [stones(20 + k, n, 0.8, 1.9) for k, n in enumerate((0, 2, 3, 1))]
NUGGETS = stones(5, 5, 1.2, 2.2)
BOULDERS = [(4.6, 4.6, 4.0), (11.9, 5.2, 3.4), (5.2, 11.9, 3.4), (12.0, 12.0, 3.4)]


def tile_pixel(px, py):
    row, tile, x, y = py // SIZE, px // SIZE, px % SIZE, py % SIZE
    ground = GROUND[min(row, 2)] if row < 3 else GROUND[0]
    earth = shade(ground, ground_shade(x, y))
    if row == 3:
        if tile == 0:  # grass hanging over the first layer's earth
            hang = 4 + int(3 * FINE(x * 2 % SIZE, 3))
            return shade(LEAF, 1.0 - y / hang + 0.2 * FINE(x, y)) if y < hang else \
                mix(earth, ground[0], 0.5) if y == hang else earth
        if tile == 1:
            crack = abs(COARSE(x, y) - 0.5) < 0.05
            return shade(((16, 16, 24), (36, 36, 48), (62, 62, 78)), 0.0 if crack else ground_shade(x, y))
        return CLEAR
    if tile < GOLD:
        return lit_stone(PEBBLES[tile], ground, x, y) or earth
    if tile == GOLD:
        return lit_stone(NUGGETS, NUGGET, x, y) or earth
    if tile == HARD:
        tones = [mix(a, b, 0.25)[:3] for a, b in zip(STONE, ground)]
        return lit_stone(BOULDERS, tones, x, y) or mix(ground[0], (0, 0, 0), 0.3)
    # The wall behind: the same ground, far darker, and darker still under a ceiling.
    depth = 0.62 if tile == DUG else 0.62 + 0.26 * max(0, 1 - y / 9)
    return mix(earth, (10, 8, 18), depth)


def make_map():
    r = random.Random(11)
    waves = [(r.uniform(0.05, 0.3), r.uniform(0.05, 0.3), r.uniform(0, 6.28)) for _ in range(7)]
    cave = lambda x, y: sum(math.sin(a * x + (b if k % 2 else -b) * y * 1.6 + c)
                            for k, (a, b, c) in enumerate(waves)) / len(waves)
    start = COLUMNS // 2
    surface = []
    for x in range(COLUMNS):
        hill = 12 + 2.2 * math.sin(x * 0.11) + 1.4 * math.sin(x * 0.27 + 1)
        surface.append(12 if abs(x - start) < 6 else int(round(hill)))
    layer_at = lambda x, y: 0 if y < 42 + 3 * math.sin(x * 0.2) else 1 if y < 80 + 4 * math.sin(x * 0.13 + 2) else 2
    veins = []
    for _ in range(150):
        veins.append((r.randrange(2, COLUMNS - 2), r.randrange(18, ROWS - 3)))
    gold = {(x + dx, y + dy) for x, y in veins for dx, dy in ((0, 0), (1, 0), (0, 1), (-1, 1)) if r.random() < 0.65}

    def solid(x, y):
        return y >= surface[x] and (y < surface[x] + 5 or cave(x, y) < 0.34)

    cells = []
    for y in range(ROWS):
        for x in range(COLUMNS):
            row = layer_at(x, y) * TILE_COLUMNS
            if y < surface[x]:
                tile = -1
            elif x in (0, COLUMNS - 1) or y == ROWS - 1:
                tile = BEDROCK
            elif y == surface[x]:
                tile = GRASS
            elif not solid(x, y):
                tile = row + (DUG_SHADED if solid(x, y - 1) else DUG)
            elif (x, y) in gold:
                tile = row + GOLD
            elif r.random() < 0.05 + 0.10 * y / ROWS:
                tile = row + HARD
            else:
                tile = row + r.choice((0, 0, 0, 1, 2, 3))
            cells.append(tile + 1)
    return cells


def main():
    os.makedirs(MAPS, exist_ok=True)
    import make_art
    make_art.ART = MAPS  # write_png writes there
    write_png("delve_tiles", SIZE * TILE_COLUMNS, SIZE * TILE_ROWS, tile_pixel)

    def solid_tile(tile, hits, worth):
        box = {"id": 1, "name": "", "type": "", "x": 0, "y": 0, "width": SIZE, "height": SIZE, "rotation": 0,
               "visible": True}
        return {"id": tile,
                "objectgroup": {"draworder": "index", "name": "", "objects": [box], "opacity": 1,
                                "type": "objectgroup", "visible": True, "x": 0, "y": 0},
                "properties": [{"name": "gold", "type": "int", "value": worth},
                               {"name": "hits", "type": "int", "value": hits}]}

    tiles = []
    for row in range(3):
        for k in range(DUG):
            tiles.append(solid_tile(row * TILE_COLUMNS + k, 3 if k == HARD else 1, row + 1 if k == GOLD else 0))
    tiles += [solid_tile(GRASS, 1, 0), solid_tile(BEDROCK, -1, 0)]
    tileset = {
        "columns": TILE_COLUMNS, "image": "delve_tiles.png", "imageheight": SIZE * TILE_ROWS,
        "imagewidth": SIZE * TILE_COLUMNS, "margin": 0, "name": "delve_tiles", "spacing": 0,
        "tilecount": TILE_COLUMNS * TILE_ROWS, "tiledversion": "1.10.2", "tileheight": SIZE, "tilewidth": SIZE,
        "type": "tileset", "version": "1.10", "tiles": tiles,
    }
    tilemap = {
        "compressionlevel": -1, "height": ROWS, "infinite": False, "nextlayerid": 2, "nextobjectid": 1,
        "orientation": "orthogonal", "renderorder": "right-down", "tiledversion": "1.10.2", "tileheight": SIZE,
        "tilewidth": SIZE, "type": "map", "version": "1.10", "width": COLUMNS,
        "tilesets": [{"firstgid": 1, "source": "delve_tiles.tsj"}],
        "layers": [{"data": make_map(), "height": ROWS, "id": 1, "name": "Ground", "opacity": 1,
                    "type": "tilelayer", "visible": True, "width": COLUMNS, "x": 0, "y": 0,
                    "properties": [{"name": "changeableCells", "type": "bool", "value": True}]}],
    }
    for name, value, indent in (("delve_tiles.tsj", tileset, 1), ("delve_map.tmj", tilemap, None)):
        with open(os.path.join(MAPS, name), "w", newline="\n") as f:
            json.dump(value, f, indent=indent)
            f.write("\n")
        print("wrote maps/" + name)


if __name__ == "__main__":
    main()
