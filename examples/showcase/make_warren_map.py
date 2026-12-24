"""Writes the warren scene's map into maps/ (python make_warren_map.py; no packages needed).

The warren is dug by source/warren.h while the game runs, so maps/warren_map.tmj is a 4x4 map of rock that only
brings in the tile set warren_tiles.tsj (its picture: warren_tiles.png) and marks its layer changeableCells.
The tiles, whose numbers warren.h knows: 0 and 1 floor, 2 rock seen from above, 3 rock with its face to the
south, 4 a floor of fresh rubble.
"""
import json
import os

from make_art import mix, rgb, write_png

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, "maps")

SIZE, TILES = 16, 5
FLOOR, FLOOR_DARK, FLOOR_LIT = rgb(92, 72, 56), rgb(78, 60, 48), rgb(110, 88, 66)
ROCK, ROCK_LIT, ROCK_DARK = rgb(50, 46, 66), rgb(66, 62, 86), rgb(38, 34, 52)
FACE, FACE_LIT, FACE_DARK = rgb(108, 98, 122), rgb(142, 132, 152), rgb(70, 62, 86)

# Pixels (x, y) of small details, by hand: the same pattern repeats on every tile, so they are few and faint.
PEBBLES = {(3, 4): FLOOR_LIT, (4, 4): FLOOR_LIT, (3, 5): FLOOR_DARK, (4, 5): FLOOR_DARK,
           (11, 10): FLOOR_LIT, (12, 11): FLOOR_DARK, (7, 13): FLOOR_DARK, (13, 2): FLOOR_DARK}
ROCK_SPECKS = {(2, 3): ROCK_LIT, (3, 3): ROCK_LIT, (3, 4): ROCK_DARK, (10, 6): ROCK_LIT, (11, 7): ROCK_DARK,
               (6, 11): ROCK_LIT, (7, 11): ROCK_LIT, (7, 12): ROCK_DARK, (13, 13): ROCK_DARK}
RUBBLE = [(3, 3, 2), (10, 4, 3), (5, 10, 3), (12, 12, 2), (8, 7, 1), (1, 13, 1), (14, 8, 1)]  # x, y, radius


def tile_pixel(px, y):
    tile, x = px // SIZE, px % SIZE
    if tile == 0:
        return FLOOR
    if tile == 1:
        return PEBBLES.get((x, y), FLOOR)
    if tile == 2:
        return ROCK_SPECKS.get((x, y), ROCK)
    if tile == 3:
        if y < 5:
            return ROCK_LIT if y == 4 else ROCK_SPECKS.get((x, y), ROCK)
        if y == 15:
            return FACE_DARK
        # Two courses of cracked stone, their joints offset, darker toward the floor.
        joint = y == 10 or (x == 5 if y < 10 else x == 12)
        return FACE_DARK if joint else FACE_LIT if y in (5, 11) else mix(FACE, FACE_DARK, (y - 5) / 20)
    for cx, cy, r in RUBBLE:
        d = (x - cx) ** 2 + (y - cy) ** 2
        if d <= r * r:
            return FACE_LIT if y < cy else FACE
        if d <= (r + 1) ** 2 and y > cy:
            return FLOOR_DARK
    return FLOOR


def main():
    os.makedirs(MAPS, exist_ok=True)
    import make_art
    make_art.ART = MAPS  # write_png writes there
    write_png("warren_tiles", SIZE * TILES, SIZE, tile_pixel)

    def solid(tile):
        box = {"id": 1, "name": "", "type": "", "x": 0, "y": 0, "width": SIZE, "height": SIZE, "rotation": 0,
               "visible": True}
        return {"id": tile, "objectgroup": {"draworder": "index", "name": "", "objects": [box], "opacity": 1,
                                            "type": "objectgroup", "visible": True, "x": 0, "y": 0}}

    tileset = {
        "columns": TILES, "image": "warren_tiles.png", "imageheight": SIZE, "imagewidth": SIZE * TILES,
        "margin": 0, "name": "warren_tiles", "spacing": 0, "tilecount": TILES, "tiledversion": "1.10.2",
        "tileheight": SIZE, "tilewidth": SIZE, "type": "tileset", "version": "1.10", "tiles": [solid(2), solid(3)],
    }
    side = 4
    tilemap = {
        "compressionlevel": -1, "height": side, "infinite": False, "nextlayerid": 2, "nextobjectid": 1,
        "orientation": "orthogonal", "renderorder": "right-down", "tiledversion": "1.10.2", "tileheight": SIZE,
        "tilewidth": SIZE, "type": "map", "version": "1.10", "width": side,
        "tilesets": [{"firstgid": 1, "source": "warren_tiles.tsj"}],
        "layers": [{"data": [3] * (side * side), "height": side, "id": 1, "name": "Rock", "opacity": 1,
                    "type": "tilelayer", "visible": True, "width": side, "x": 0, "y": 0,
                    "properties": [{"name": "changeableCells", "type": "bool", "value": True}]}],
    }
    for name, value in (("warren_tiles.tsj", tileset), ("warren_map.tmj", tilemap)):
        with open(os.path.join(MAPS, name), "w", newline="\n") as f:
            json.dump(value, f, indent=1)
            f.write("\n")
        print("wrote maps/" + name)


if __name__ == "__main__":
    main()
