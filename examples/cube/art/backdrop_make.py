"""Makes backdrop.png and backdrop_depth.png for scenes/backdrop.scene.json (RearPlane3D).

    python art/backdrop_make.py

A sky, three pillars and a floor, 256 x 256 (a power of two, so no padding), and its depth map: grey runs
from the camera's zNear (black) to its zFar (white), linear in metres, so the scene's camera must keep
ZNEAR and ZFAR below. The outer
pillars stand 4 m away, in front of the cube swinging 5.5 m away; the middle one 8 m away, behind it.
Plain Python (zlib), no image library.
"""

import struct
import zlib
from pathlib import Path

W, H = 256, 256  # the screen shows rows 0..191; the rest only when scrolled
ZNEAR, ZFAR = 0.5, 20.0
PILLARS = [(80, 4.0), (128, 8.0), (176, 4.0)]  # centre x, distance in metres
PILLAR_HALF = 10
HORIZON = 150  # the floor's first row


def grey(metres):
    return round(max(0.0, min(1.0, (metres - ZNEAR) / (ZFAR - ZNEAR))) * 255)


def pixel(x, y):
    """(r, g, b) and the distance in metres (None: the sky, far)."""
    for cx, metres in PILLARS:
        if abs(x - cx) <= PILLAR_HALF:
            shade = 1.0 - 0.5 * abs(x - cx + 4) / PILLAR_HALF  # lit from the left
            stone = round(150 * shade + 40)
            return (stone, stone - 10, stone - 30), metres
    if y >= HORIZON:
        t = min(1.0, (y - HORIZON) / (191 - HORIZON))  # 0 at the horizon, 1 at the screen's bottom
        return (round(60 + 40 * t), round(90 + 50 * t), 40), 12.0 + (3.0 - 12.0) * t
    t = y / HORIZON
    return (round(40 + 120 * t), round(70 + 120 * t), round(160 + 80 * t)), None


def write_png(path, rows, colour_type):
    """rows: a list of bytes, one per row; colour_type 2 (RGB) or 0 (grey)."""
    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", W, H, 8, colour_type, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) +
                     chunk(b"IEND", b""))


def main():
    here = Path(__file__).resolve().parent
    colours, depths = [], []
    for y in range(H):
        c, d = bytearray(), bytearray()
        for x in range(W):
            rgb, metres = pixel(x, y)
            c += bytes(rgb)
            d.append(255 if metres is None else grey(metres))
        colours.append(bytes(c))
        depths.append(bytes(d))
    write_png(here / "backdrop.png", colours, 2)
    write_png(here / "backdrop_depth.png", depths, 0)


if __name__ == "__main__":
    main()
