"""Writes the quarry scene's map into maps/ (python make_quarry_map.py; no packages needed).

maps/quarry_map.tmj (open it in Tiled to change it), its tile set quarry_tiles.tsj and the tiles'
picture quarry_tiles.png. Tile 0 is rock with a full collision box. Tiles 1 (spikes) and 2 (water) have
shapes with the bool property "area": they block nothing, and Area2Ds detect them. Tile 3 is a grate:
12 pixels of iron and a 4-pixel slot. A tile's "kind" says what it is to the scene's script.
"""
import json
import os

import make_art
from make_art import CLEAR, mix, rgb, write_png

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, "maps")

TILES = {".": 0, "#": 1, "^": 2, "~": 3, "=": 4}  # gids: tile + 1, 0 for none
ROWS = [
    "................",
    "................",
    "................",
    "................",
    "................",
    ".........=====..",
    "................",
    "..====..........",
    "................",
    "......^^........",
    "##########~~~###",
    "################",
]
ROCK, ROCK_LIT, ROCK_DARK = rgb(120, 96, 84), rgb(168, 140, 112), rgb(84, 66, 66)
STEEL, STEEL_DARK = rgb(214, 220, 232), rgb(120, 130, 156)
WATER, FOAM = rgb(40, 104, 176), rgb(150, 210, 240)
DEEP = rgb(32, 72, 124)


def tile_pixel(x, y):
    tile, x = x // 16, x % 16
    if tile == 0:  # rock: a lit top edge, a few darker chips
        if y < 2:
            return ROCK_LIT
        return ROCK_DARK if (x * 7 + y * 5) % 23 < 3 else ROCK
    if tile == 1:  # two spikes, each 8 wide and 12 high
        half = (y - 4) // 3
        d = x % 8 - 4
        if y < 4 or not -half <= d <= half:
            return CLEAR
        return STEEL if d < 0 else STEEL_DARK
    if tile == 2:  # water: a foam line, darker below
        return FOAM if y == 2 + (x // 4) % 2 else (CLEAR if y < 2 else mix(WATER, DEEP, y / 16))
    if x >= 12 or y >= 8:  # the grate's slot, and the air under it
        return CLEAR
    return STEEL if y < 2 else STEEL_DARK if (x + y) % 4 else CLEAR


def box(x, y, width, height, area=False):
    shape = {"id": 1, "name": "", "type": "", "x": x, "y": y, "width": width, "height": height,
             "rotation": 0, "visible": True}
    if area:
        shape["properties"] = [{"name": "area", "type": "bool", "value": True}]
    return shape


def tile(number, kind, shape):
    return {"id": number, "properties": [{"name": "kind", "type": "string", "value": kind}],
            "objectgroup": {"draworder": "index", "name": "", "objects": [shape], "opacity": 1,
                            "type": "objectgroup", "visible": True, "x": 0, "y": 0}}


def main():
    os.makedirs(MAPS, exist_ok=True)
    make_art.ART = MAPS  # write_png writes there
    write_png("quarry_tiles", 64, 16, tile_pixel)
    tileset = {
        "columns": 4, "image": "quarry_tiles.png", "imageheight": 16, "imagewidth": 64, "margin": 0,
        "name": "quarry_tiles", "spacing": 0, "tilecount": 4, "tiledversion": "1.10.2", "tileheight": 16,
        "tilewidth": 16, "type": "tileset", "version": "1.10",
        "tiles": [tile(0, "rock", box(0, 0, 16, 16)), tile(1, "spikes", box(1, 6, 14, 10, area=True)),
                  tile(2, "water", box(0, 4, 16, 12, area=True)), tile(3, "grate", box(0, 0, 12, 8))],
    }
    width, height = len(ROWS[0]), len(ROWS)
    tilemap = {
        "compressionlevel": -1, "height": height, "infinite": False, "nextlayerid": 2, "nextobjectid": 1,
        "orientation": "orthogonal", "renderorder": "right-down", "tiledversion": "1.10.2",
        "tileheight": 16, "tilewidth": 16, "type": "map", "version": "1.10", "width": width,
        "tilesets": [{"firstgid": 1, "source": "quarry_tiles.tsj"}],
        "layers": [{"data": [TILES[c] for row in ROWS for c in row], "height": height, "id": 1,
                    "name": "Rock", "opacity": 1, "type": "tilelayer", "visible": True, "width": width,
                    "x": 0, "y": 0}],
    }
    for name, value in (("quarry_tiles.tsj", tileset), ("quarry_map.tmj", tilemap)):
        with open(os.path.join(MAPS, name), "w", newline="\n") as f:
            json.dump(value, f, indent=1)
            f.write("\n")
        print("wrote maps/" + name)


if __name__ == "__main__":
    main()
