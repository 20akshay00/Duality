"""Makes the art of course example 04 (site/onboarding/backgrounds.md). Run once from this folder
with any Python 3: `py make_art.py`. The results are committed, so a build doesn't need it.

  maps/track_tiles.png, maps/track_tiles.tsj   a tile set of eight 16x16 tiles
  maps/track.tmj                               a 128 x 12 tile map (2048 x 192 pixels) of them
  art/backgrounds/sky.png                      256 x 192, flat bands of colour: few distinct tiles
  art/backgrounds/plasma.png                   256 x 192, no two 8x8 tiles alike: 768 tiles
  art/backgrounds/dial.png                     128 x 128, a dial with mirror symmetry

Plain Python (zlib), no imaging library.
"""

import json
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))


def write_png(path, width, height, pixels):
    """pixels: width * height (r, g, b, a) tuples, row by row."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter: none
        for x in range(width):
            raw.extend(pixels[y * width + x])

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def rgb(hex_colour, a=255):
    v = int(hex_colour.lstrip("#"), 16)
    return (v >> 16 & 255, v >> 8 & 255, v & 255, a)


CLEAR = (0, 0, 0, 0)

# --- The tile set ----------------------------------------------------------------------------------

GRASS, DIRT, BRICK, CRATE, FLOWER, POST, STONE, DIRT_DARK = range(8)


def tile_pixel(tile, x, y):
    """One pixel of a 16x16 tile."""
    if tile == GRASS:  # a grass edge over dirt
        if y < 4 or (y < 6 and (x * 5) % 7 < 3):
            return rgb("#5fbf3f") if y > 0 else rgb("#8fdf5f")
        return rgb("#8a5a32") if (x * 3 + y * 5) % 11 else rgb("#6e4526")
    if tile == DIRT:
        return rgb("#8a5a32") if (x * 3 + y * 5) % 11 else rgb("#6e4526")
    if tile == DIRT_DARK:
        return rgb("#6e4526") if (x * 7 + y * 3) % 13 else rgb("#553519")
    if tile == BRICK:  # two rows of bricks, offset
        if y % 8 == 7 or (x + (4 if y >= 8 else 0)) % 8 == 7:
            return rgb("#5a2b20")
        return rgb("#b4523a") if y % 8 else rgb("#d06a4e")
    if tile == CRATE:
        if x in (0, 15) or y in (0, 15):
            return rgb("#5a3a18")
        if x == y or x == 15 - y:
            return rgb("#7a5226")
        return rgb("#c08a48")
    if tile == FLOWER:  # on transparent
        if x == 7 and y >= 8:
            return rgb("#3f9f2f")
        if (x - 7) ** 2 + (y - 6) ** 2 <= 6:
            return rgb("#ffd84a") if (x - 7) ** 2 + (y - 6) ** 2 <= 1 else rgb("#ff6fa8")
        return CLEAR
    if tile == POST:  # a fence post on transparent
        if 6 <= x <= 9:
            return rgb("#e8e0c8") if x < 8 else rgb("#b8ae94")
        if y in (5, 6, 11, 12):
            return rgb("#d8d0b8")
        return CLEAR
    if tile == STONE:
        if x in (0, 15) or y in (0, 15):
            return rgb("#4a4f5c")
        return rgb("#8c93a3") if (x // 4 + y // 4) % 2 else rgb("#7a8190")
    return CLEAR


def make_tile_set():
    cols, rows = 4, 2
    w, h = cols * 16, rows * 16
    pixels = []
    for y in range(h):
        for x in range(w):
            tile = (y // 16) * cols + x // 16
            pixels.append(tile_pixel(tile, x % 16, y % 16))
    write_png(os.path.join(HERE, "maps", "track_tiles.png"), w, h, pixels)
    tsj = {"columns": cols, "image": "track_tiles.png", "imageheight": h, "imagewidth": w, "margin": 0,
           "name": "track_tiles", "spacing": 0, "tilecount": cols * rows, "tiledversion": "1.10.2",
           "tileheight": 16, "tilewidth": 16, "type": "tileset", "version": "1.10"}
    with open(os.path.join(HERE, "maps", "track_tiles.tsj"), "w", newline="\n") as f:
        json.dump(tsj, f, indent=1)
        f.write("\n")


def make_map():
    width, height = 128, 12
    cells = [[0] * width for _ in range(height)]  # Tiled's numbers: 0 empty, tile + 1

    def put(x, y, tile):
        if 0 <= x < width and 0 <= y < height:
            cells[y][x] = tile + 1

    for x in range(width):
        if 40 <= x < 44 or 90 <= x < 93:  # gaps
            continue
        top = 9 - (1 if 20 <= x < 30 else 0) - (2 if 60 <= x < 70 else 0)
        put(x, top, GRASS)
        for y in range(top + 1, height):
            put(x, y, DIRT_DARK if y == height - 1 else DIRT)
        if x % 9 == 4:
            put(x, top - 1, FLOWER)
        if 100 <= x < 112 and x % 2 == 0:
            put(x, top - 1, POST)
    for x in range(34, 40):  # brick platforms
        put(x, 5, BRICK)
    for x in range(76, 84):
        put(x, 4, BRICK)
    for x, y in ((50, 8), (51, 8), (50, 7), (118, 8)):  # crates
        put(x, y, CRATE)
    for x in range(86, 96):  # a stone bridge over the second gap
        put(x, 6, STONE)

    tmj = {"compressionlevel": -1, "height": height, "infinite": False,
           "layers": [{"data": [c for row in cells for c in row], "height": height, "id": 1, "name": "Ground",
                       "opacity": 1, "type": "tilelayer", "visible": True, "width": width, "x": 0, "y": 0}],
           "nextlayerid": 2, "nextobjectid": 1, "orientation": "orthogonal", "renderorder": "right-down",
           "tiledversion": "1.10.2", "tileheight": 16, "tilesets": [{"firstgid": 1, "source": "track_tiles.tsj"}],
           "tilewidth": 16, "type": "map", "version": "1.10", "width": width}
    with open(os.path.join(HERE, "maps", "track.tmj"), "w", newline="\n") as f:
        json.dump(tmj, f)
        f.write("\n")


# --- Background images ------------------------------------------------------------------------------

def make_sky():
    """Bands of flat colour, 8 pixels each, and a sun: most tiles repeat."""
    w, h = 256, 192
    bands = ["#2a5aa8", "#3466b4", "#3e72c0", "#4a80cc", "#588ed6", "#689ce0", "#78aae6", "#88b6ec",
             "#98c2f0", "#a8ccf2", "#b8d6f4", "#c8e0f6", "#d6e8f8", "#e2eef8", "#ecf2f8", "#f4f6f8"]
    pixels = []
    for y in range(h):
        for x in range(w):
            if (x - 200) ** 2 + (y - 40) ** 2 <= 18 ** 2:
                pixels.append(rgb("#fff0a0"))
            else:
                pixels.append(rgb(bands[min(y // 12, len(bands) - 1)]))
    write_png(os.path.join(HERE, "art", "backgrounds", "sky.png"), w, h, pixels)


def make_plasma():
    """Smooth colour everywhere, in 240 colours: no two 8x8 tiles alike."""
    w, h = 256, 192
    steps = 240
    ramp = []
    for i in range(steps):
        t = i / steps
        ramp.append((int(40 + 60 * math.sin(2 * math.pi * t) + 60), int(30 + 40 * math.sin(2 * math.pi * t + 2.1) + 40),
                     int(80 + 70 * math.sin(2 * math.pi * t + 4.2) + 70), 255))
    pixels = []
    for y in range(h):
        for x in range(w):
            v = (math.sin(x / 19.0) + math.sin(y / 13.0) + math.sin((x + y) / 23.0) +
                 math.sin(math.hypot(x - 128, y - 96) / 11.0))
            pixels.append(ramp[int((v + 4) / 8 * (steps - 1))])
    write_png(os.path.join(HERE, "art", "backgrounds", "plasma.png"), w, h, pixels)


def make_dial():
    """A ring with sixteen ticks and a four-pointed star; mirror symmetric, so mirrored tiles repeat."""
    size = 128
    c = (size - 1) / 2
    pixels = []
    for y in range(size):
        for x in range(size):
            dx, dy = x - c, y - c
            r = math.hypot(dx, dy)
            a = math.atan2(dy, dx)
            ax, ay = abs(dx), abs(dy)
            if r > 63:
                pixels.append(CLEAR)
            elif r > 58:
                pixels.append(rgb("#30333a"))
            elif r > 50:
                tick = (a / (2 * math.pi) * 16) % 1
                pixels.append(rgb("#ffe070") if tick < 0.12 or tick > 0.88 else rgb("#f4f1e8"))
            elif ax + ay * 4 < 48 or ay + ax * 4 < 48:  # the star's four points
                north = dy < 0 and ax < ay
                pixels.append(rgb("#e0483a") if north else rgb("#4a5060"))
            elif r < 6:
                pixels.append(rgb("#30333a"))
            else:
                pixels.append(rgb("#dfe6f0") if r < 46 else rgb("#c8d2e0"))
    write_png(os.path.join(HERE, "art", "backgrounds", "dial.png"), size, size, pixels)


if __name__ == "__main__":
    make_tile_set()
    make_map()
    make_sky()
    make_plasma()
    make_dial()
    print("art written")
