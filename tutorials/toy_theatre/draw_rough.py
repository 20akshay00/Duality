"""Draws the rough version's placeholder art and its map. Run from anywhere (needs Pillow)."""
import json
from pathlib import Path
from PIL import Image, ImageDraw

HERE = Path(__file__).parent


def picture(name, w, h, draw, folder="art"):
    im = Image.new("RGBA", (w, h))
    draw(ImageDraw.Draw(im))
    im.save(HERE / folder / f"{name}.png")


def backdrop(d):
    d.rectangle([0, 0, 255, 191], fill="#304878")
    for x in range(0, 256, 64):
        d.ellipse([x - 8, 110, x + 72, 230], fill="#405c90")


def backstage(d):
    d.rectangle([0, 0, 255, 191], fill="#3a2830")
    for x in range(0, 256, 32):
        d.line([x, 0, x, 191], fill="#2c1e26", width=2)
    d.ellipse([28, 48, 132, 152], fill="#503840")
    d.rectangle([184, 0, 232, 191], fill="#503840")


def wheel(d):
    d.ellipse([8, 8, 55, 55], outline="#c8a060", width=5)
    d.line([32, 8, 32, 55], fill="#c8a060", width=4)
    d.line([8, 32, 55, 32], fill="#c8a060", width=4)
    d.ellipse([24, 0, 39, 15], fill="#f06050")


def handle(d):
    d.rectangle([14, 0, 17, 20], fill="#e0c890")
    d.rounded_rectangle([4, 18, 27, 30], 4, fill="#f06050")


def rope(d):
    d.rectangle([6, 0, 9, 63], fill="#e0c890")


def cloud(d):
    d.rounded_rectangle([0, 4, 63, 23], 9, fill="#f0f0f8")
    d.rectangle([12, 0, 13, 6], fill="#e0c890")
    d.rectangle([50, 0, 51, 6], fill="#e0c890")


def gate(d):
    d.rectangle([0, 0, 31, 63], fill="#805838")
    for x in (4, 14, 24):
        d.rectangle([x, 0, x + 3, 63], fill="#c08850")


def actor(d):
    d.rectangle([4, 0, 11, 3], fill="#f0d060")
    d.rectangle([4, 4, 11, 10], fill="#f0c0a0")
    d.rectangle([3, 11, 12, 19], fill="#c04060")
    d.rectangle([4, 20, 6, 23], fill="#303040")
    d.rectangle([9, 20, 11, 23], fill="#303040")


def light(d):
    d.polygon([(20, 0), (43, 0), (63, 63), (0, 63)], fill="#f8e890")


def tiles(d):
    d.rectangle([0, 0, 15, 15], fill="#a06840")
    d.rectangle([0, 0, 15, 4], fill="#d89858")
    d.rectangle([16, 0, 31, 15], fill="#805030")


picture("backdrop", 256, 192, backdrop)
picture("backstage", 256, 192, backstage)
picture("wheel", 64, 64, wheel)
picture("handle", 32, 32, handle)
picture("rope", 16, 64, rope)
picture("cloud", 64, 32, cloud)
picture("gate", 32, 64, gate)
picture("actor", 16, 24, actor)
picture("light", 64, 64, light)
picture("tiles", 32, 16, tiles, "maps")

W, H, FLOOR = 48, 12, 10  # in tiles of 16 pixels: three screens wide


def solid(x, y):
    if x in (0, W - 1):
        return True          # the ends of the stage
    if 12 <= x <= 14:
        return False         # the gap
    if 6 <= x <= 8:
        return y >= 8        # a low hill
    if 22 <= x <= 27:
        return y >= 4        # the high ledge
    if 35 <= x <= 36 and y <= 5:
        return True          # the castle wall over the gate
    return y >= FLOOR


data = [0 if not solid(x, y) else 1 if y > 0 and not solid(x, y - 1) else 2 for y in range(H) for x in range(W)]
box = {"draworder": "index", "name": "", "opacity": 1, "type": "objectgroup", "visible": True, "x": 0, "y": 0,
       "objects": [{"id": 1, "x": 0, "y": 0, "width": 16, "height": 16, "name": "", "rotation": 0, "type": "",
                    "visible": True}]}
tileset = {"columns": 2, "image": "tiles.png", "imageheight": 16, "imagewidth": 32, "margin": 0, "name": "tiles",
           "spacing": 0, "tilecount": 2, "tileheight": 16, "tilewidth": 16, "type": "tileset", "version": "1.10",
           "tiles": [{"id": 0, "objectgroup": box}, {"id": 1, "objectgroup": box}]}
stage = {"width": W, "height": H, "tilewidth": 16, "tileheight": 16, "infinite": False, "nextlayerid": 2,
         "nextobjectid": 1, "orientation": "orthogonal", "renderorder": "right-down", "type": "map", "version": "1.10",
         "tilesets": [{"firstgid": 1, "source": "tiles.tsj"}],
         "layers": [{"data": data, "height": H, "width": W, "id": 1, "name": "Ground", "opacity": 1,
                     "type": "tilelayer", "visible": True, "x": 0, "y": 0}]}
(HERE / "maps" / "tiles.tsj").write_text(json.dumps(tileset, indent=1) + "\n", encoding="utf-8", newline="\n")
(HERE / "maps" / "stage.tmj").write_text(json.dumps(stage) + "\n", encoding="utf-8", newline="\n")
