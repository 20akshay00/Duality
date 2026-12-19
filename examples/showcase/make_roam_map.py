"""Writes the roam scene's map into maps/ (python make_roam_map.py; no packages needed).

maps/roam_map.tmj: 128x128 tiles of 16 pixels, a 2048x2048-pixel map, four times the
hardware map's 512 (game-features-plan.md, F8). Its floor is diagonal stripes 8 pixels wide that
run unbroken across tiles, so a cell row or column drawn late or in the wrong place shows as a
break in the lines. Walls of tile 2 (a full collision box) close the border, and 2x2 pillars every
16 tiles are landmarks. Tile set roam_tiles.tsj, picture roam_tiles.png.
"""
import json
import os

from make_art import rgb, write_png

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, "maps")

SIZE = 128  # tiles a side
STRIPES = [rgb(60, 74, 96), rgb(72, 90, 112), rgb(86, 104, 124), rgb(72, 90, 112)]
WALL, WALL_EDGE = rgb(150, 130, 104), rgb(104, 88, 70)


def tile_pixel(x, y):
    # Tiles 0 and 1: stripes by (world x + world y) / 8 mod 4. A tile at (tx, ty) adds 16 (tx + ty),
    # two stripes; tile 1 is the odd one, shifted by two stripes.
    if x < 32:
        phase = 2 if x >= 16 else 0
        return STRIPES[((x % 16 + y) // 8 + phase) % 4]
    x -= 32  # tile 2: a wall
    return WALL_EDGE if x in (0, 15) or y in (0, 15) else WALL


def is_wall(tx, ty):
    border = tx in (0, SIZE - 1) or ty in (0, SIZE - 1)
    pillar = tx % 16 in (7, 8) and ty % 16 in (7, 8)
    return border or pillar


def main():
    os.makedirs(MAPS, exist_ok=True)
    import make_art
    make_art.ART = MAPS  # write_png writes there
    write_png("roam_tiles", 48, 16, tile_pixel)
    box = {"id": 1, "name": "", "type": "", "x": 0, "y": 0, "width": 16, "height": 16,
           "rotation": 0, "visible": True}
    tileset = {
        "columns": 3, "image": "roam_tiles.png", "imageheight": 16, "imagewidth": 48, "margin": 0,
        "name": "roam_tiles", "spacing": 0, "tilecount": 3, "tiledversion": "1.10.2", "tileheight": 16,
        "tilewidth": 16, "type": "tileset", "version": "1.10",
        "tiles": [{"id": 2, "objectgroup": {"draworder": "index", "name": "", "objects": [box],
                                            "opacity": 1, "type": "objectgroup", "visible": True,
                                            "x": 0, "y": 0}}],
    }
    # gids: tile + 1
    data = [3 if is_wall(tx, ty) else 1 + (tx + ty) % 2 for ty in range(SIZE) for tx in range(SIZE)]
    tilemap = {
        "compressionlevel": -1, "height": SIZE, "infinite": False, "nextlayerid": 2, "nextobjectid": 1,
        "orientation": "orthogonal", "renderorder": "right-down", "tiledversion": "1.10.2",
        "tileheight": 16, "tilewidth": 16, "type": "map", "version": "1.10", "width": SIZE,
        "tilesets": [{"firstgid": 1, "source": "roam_tiles.tsj"}],
        "layers": [{"data": data, "height": SIZE, "id": 1, "name": "Ground", "opacity": 1,
                    "type": "tilelayer", "visible": True, "width": SIZE, "x": 0, "y": 0}],
    }
    for name, value, indent in (("roam_tiles.tsj", tileset, 1), ("roam_map.tmj", tilemap, None)):
        with open(os.path.join(MAPS, name), "w", newline="\n") as f:
            json.dump(value, f, indent=indent)  # the map on one line: 16384 cells
            f.write("\n")
        print("wrote maps/" + name)


if __name__ == "__main__":
    main()
