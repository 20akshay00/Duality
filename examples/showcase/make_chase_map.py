"""Writes the chase scene's map into maps/ (python make_chase_map.py; no packages needed).

maps/chase_map.tmj (open it in Tiled to change it), its tile set chase_tiles.tsj and the
tiles' picture chase_tiles.png: tile 0 a floor, tile 1 a wall with a full collision box.
The scene scenes/chase.scene.json places the player and the enemies by cell: keep them on floor.
"""
import json
import os

from make_art import mix, rgb, write_png

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, "maps")

ROWS = [
    "################",
    "#..............#",
    "#..####...#....#",
    "#.....#...#....#",
    "#.....#...####.#",
    "#.....#........#",
    "#.....#........#",
    "#.###.....###..#",
    "#...#.......#..#",
    "#...#.......#..#",
    "#...........#..#",
    "################",
]
FLOOR_A, FLOOR_B = rgb(70, 86, 74), rgb(60, 74, 64)
WALL_TOP, WALL_SIDE = rgb(150, 130, 104), rgb(104, 88, 70)


def tile_pixel(x, y):
    if x < 16:  # floor: a faint checker of 4x4 pixels
        return FLOOR_A if (x // 4 + y // 4) % 2 == 0 else FLOOR_B
    x -= 16  # wall: lit top face, darker lower edge
    edge = x == 0 or x == 15 or y == 0
    return mix(WALL_TOP, WALL_SIDE, 0.5) if edge else (WALL_TOP if y < 11 else WALL_SIDE)


def main():
    os.makedirs(MAPS, exist_ok=True)
    import make_art
    make_art.ART = MAPS  # write_png writes there
    write_png("chase_tiles", 32, 16, tile_pixel)
    box = {"id": 1, "name": "", "type": "", "x": 0, "y": 0, "width": 16, "height": 16,
           "rotation": 0, "visible": True}
    tileset = {
        "columns": 2, "image": "chase_tiles.png", "imageheight": 16, "imagewidth": 32, "margin": 0,
        "name": "chase_tiles", "spacing": 0, "tilecount": 2, "tiledversion": "1.10.2", "tileheight": 16,
        "tilewidth": 16, "type": "tileset", "version": "1.10",
        "tiles": [{"id": 1, "objectgroup": {"draworder": "index", "name": "", "objects": [box],
                                            "opacity": 1, "type": "objectgroup", "visible": True,
                                            "x": 0, "y": 0}}],
    }
    width, height = len(ROWS[0]), len(ROWS)
    data = [2 if c == "#" else 1 for row in ROWS for c in row]  # gids: tile + 1
    tilemap = {
        "compressionlevel": -1, "height": height, "infinite": False, "nextlayerid": 2, "nextobjectid": 1,
        "orientation": "orthogonal", "renderorder": "right-down", "tiledversion": "1.10.2",
        "tileheight": 16, "tilewidth": 16, "type": "map", "version": "1.10", "width": width,
        "tilesets": [{"firstgid": 1, "source": "chase_tiles.tsj"}],
        "layers": [{"data": data, "height": height, "id": 1, "name": "Walls", "opacity": 1,
                    "type": "tilelayer", "visible": True, "width": width, "x": 0, "y": 0}],
    }
    for name, value in (("chase_tiles.tsj", tileset), ("chase_map.tmj", tilemap)):
        with open(os.path.join(MAPS, name), "w", newline="\n") as f:
            json.dump(value, f, indent=1)
            f.write("\n")
        print("wrote maps/" + name)


if __name__ == "__main__":
    main()
