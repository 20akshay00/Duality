"""Draws the rough version's placeholder art and its two maps. Run from anywhere."""
import json
from pathlib import Path
from PIL import Image, ImageDraw

HERE = Path(__file__).parent
NOW = dict(sky="#28384a", bar="#38506a", top="#6a9a48", fill="#5a4a40")
THEN = dict(sky="#e8dcb0", bar="#f8f0d0", top="#d07848", fill="#a85838")


def picture(w, h, name, draw):
    im = Image.new("RGBA", (w, h))
    draw(ImageDraw.Draw(im))
    im.save(HERE / "art" / f"{name}.png")


def greenhouse(c):
    def draw(d):
        d.rectangle([0, 0, 255, 191], fill=c["sky"])
        for x in range(0, 256, 64):
            d.rectangle([x, 0, x + 3, 191], fill=c["bar"])
        for y in range(32, 192, 64):
            d.rectangle([0, y, 255, y + 3], fill=c["bar"])
    return draw


def tree(d):
    d.rectangle([28, 8, 35, 63], fill="#7a5030")
    d.rounded_rectangle([4, 0, 59, 15], 7, fill="#58b050")
    d.rectangle([10, 0, 53, 3], fill="#98e070")


def trunk(d):
    d.rectangle([4, 0, 11, 31], fill="#7a5030")


def pot(d):
    d.rectangle([14, 6, 17, 16], fill="#7a5030")
    d.ellipse([6, 0, 25, 10], fill="#58b050")
    d.polygon([(6, 16), (25, 16), (22, 31), (9, 31)], fill="#c05838")
    d.rectangle([4, 15, 27, 19], fill="#e07850")


def cabinet(d):
    d.rectangle([0, 0, 63, 63], fill="#805838")
    for x in (4, 34):
        d.rectangle([x, 4, x + 25, 59], fill="#a07850")
    d.rectangle([26, 30, 27, 35], fill="#f0d060")
    d.rectangle([36, 30, 37, 35], fill="#f0d060")


def gardener(d):
    d.rectangle([3, 0, 12, 3], fill="#f0d060")
    d.rectangle([4, 4, 11, 10], fill="#f0c0a0")
    d.rectangle([3, 11, 12, 19], fill="#4070d0")
    d.rectangle([4, 20, 6, 23], fill="#303040")
    d.rectangle([9, 20, 11, 23], fill="#303040")


def door(d):
    d.rectangle([4, 0, 27, 47], fill="#f0d060")
    d.rectangle([8, 4, 23, 47], fill="#805020")


def tiles():
    im = Image.new("RGBA", (64, 16))
    d = ImageDraw.Draw(im)
    for i, c in enumerate((NOW, THEN)):
        x = i * 32
        d.rectangle([x, 0, x + 31, 15], fill=c["fill"])
        d.rectangle([x, 0, x + 15, 4], fill=c["top"])
    im.save(HERE / "maps" / "tiles.png")
    box = lambda: {"draworder": "index", "name": "", "opacity": 1, "type": "objectgroup", "visible": True, "x": 0, "y": 0,
                   "objects": [{"id": 1, "x": 0, "y": 0, "width": 16, "height": 16, "name": "", "rotation": 0,
                                "type": "", "visible": True}]}
    tileset = {"columns": 4, "image": "tiles.png", "imageheight": 16, "imagewidth": 64, "margin": 0, "name": "tiles",
               "spacing": 0, "tilecount": 4, "tileheight": 16, "tilewidth": 16, "type": "tileset", "version": "1.10",
               "tiles": [{"id": i, "objectgroup": box()} for i in range(4)]}
    (HERE / "maps" / "tiles.tsj").write_text(json.dumps(tileset, indent=1), encoding="utf-8", newline="\n")


W, H, GROUND = 48, 12, 10  # in tiles of 16 pixels: three screens wide


def solid(x, y, now):
    if now and 18 <= x <= 20:
        return y >= 5            # a fallen wall
    if x in (0, W - 1):
        return True              # the ends of the level
    if now and 26 <= x <= 35:
        return False             # the floor fell in
    return y >= GROUND


def level(name, now):
    first = 1 if now else 3
    data = [first + (y > 0 and solid(x, y - 1, now)) if solid(x, y, now) else 0 for y in range(H) for x in range(W)]
    layer = {"data": data, "height": H, "width": W, "id": 1, "name": "Ground", "opacity": 1, "type": "tilelayer",
             "visible": True, "x": 0, "y": 0}
    m = {"width": W, "height": H, "tilewidth": 16, "tileheight": 16, "infinite": False, "layers": [layer],
         "nextlayerid": 2, "nextobjectid": 1, "orientation": "orthogonal", "renderorder": "right-down",
         "tilesets": [{"firstgid": 1, "source": "tiles.tsj"}], "type": "map", "version": "1.10"}
    (HERE / "maps" / f"{name}.tmj").write_text(json.dumps(m), encoding="utf-8", newline="\n")


picture(256, 192, "now", greenhouse(NOW))
picture(256, 192, "then", greenhouse(THEN))
picture(64, 64, "tree", tree)
picture(16, 32, "trunk", trunk)
picture(32, 32, "pot", pot)
picture(64, 64, "cabinet", cabinet)
picture(16, 24, "gardener", gardener)
picture(32, 48, "door", door)
tiles()
level("now", True)
level("then", False)
