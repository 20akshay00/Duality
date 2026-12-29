# Makes the particle textures of the sparks scene (scenes/sparks.scene.json): white, so the effects'
# colours tint them.
#   particle_glow.png   16 x 16, a soft round dot: alpha falls off smoothly from the centre (A5I3: 32 levels)
#   particle_flake.png  16 x 16, a six-armed star, alpha on or off (for Cutout layers)
# Run from this folder: python particles_make.py

import math
import struct
import zlib


def write_png(path, width, height, rgba):
    rows = b"".join(b"\x00" + bytes(rgba[y * width * 4:(y + 1) * width * 4]) for y in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(rows, 9)))
        f.write(chunk(b"IEND", b""))


def glow(size=16):
    out = []
    c = (size - 1) / 2
    for y in range(size):
        for x in range(size):
            r = math.hypot(x - c, y - c) / (size / 2)
            a = max(0.0, 1.0 - r * r) ** 2
            out += [255, 255, 255, round(a * 255)]
    return out


def flake(size=16):
    out = []
    c = (size - 1) / 2
    for y in range(size):
        for x in range(size):
            dx, dy = x - c, y - c
            r = math.hypot(dx, dy)
            angle = math.atan2(dy, dx)
            # Six arms: near a multiple of 60 degrees, thinner towards the tips; a small hub.
            arm = abs(((angle + math.pi / 6) % (math.pi / 3)) - math.pi / 6) * r
            inside = r < 2.2 or (r < 7.6 and arm < 1.1 - r * 0.06)
            out += [255, 255, 255, 255 if inside else 0]
    return out


write_png("particle_glow.png", 16, 16, glow())
write_png("particle_flake.png", 16, 16, flake())
