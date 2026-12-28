"""Renders the game's art into art/ (python make_art.py; needs Pillow and Blender 4.4).

Rendering takes about 7 minutes; the renders stay in build/renders/, and `python make_art.py keep` starts from
those, to change only what happens after them.

models/pond_blender.py draws everything at four times its size; this script shrinks it and brings it into
the DS's formats: the pond as four screen pictures of 255 colours, near and far, as each player sees it, and
the pieces as sprites of 255 colours. A sprite's pixel is there or not, so a piece's shadow is a sprite
of its own, which the scene draws see-through.
"""
import os
import subprocess
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art")
RENDERS = os.path.join(HERE, "build", "renders")
BLENDER = os.environ.get("BLENDER", r"C:\Program Files\Blender Foundation\Blender 4.4\blender.exe")
SCALE = 4


def render(what, samples):
    out = os.path.join(RENDERS, what + ".png")
    if "keep" not in sys.argv:
        subprocess.run([BLENDER, "--background", "--python", os.path.join(HERE, "models", "pond_blender.py"), "--",
                        what, out, str(SCALE), str(samples)], check=True, stdout=subprocess.DEVNULL)
    return Image.open(out).convert("RGBA")


def reduce_colours(image):
    """255 colours, dithered: the pond's slow gradients would show bands without it. The k-means passes keep
    colours for the lanterns' glow, which is few pixels beside the ice."""
    image = image.convert("RGB")
    palette = image.quantize(255, method=Image.Quantize.MAXCOVERAGE, kmeans=12)
    return image.quantize(palette=palette, dither=Image.Dither.FLOYDSTEINBERG)


def pond(what, name):
    picture = render(what, 64).resize((256, 384), Image.LANCZOS)
    for part, top in (("far", 0), ("near", 192)):
        reduce_colours(picture.crop((0, top, 256, top + 192))).convert("RGB").save(os.path.join(ART, f"{name}_{part}.png"))


def piece(what, name, size):
    picture = render(what, 128).resize((64, 64), Image.LANCZOS)
    edge = (64 - size) // 2
    picture = picture.crop((edge, edge, 64 - edge, 64 - edge))
    solid = picture.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    colours = picture.convert("RGB").quantize(64, dither=Image.Dither.NONE).convert("RGB")
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(colours, (0, 0), solid)
    out.save(os.path.join(ART, name + ".png"))


def shadow(name, size, radius):
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(out).ellipse([size / 2 - radius, size / 2 - radius, size / 2 + radius - 1, size / 2 + radius - 1],
                                fill=(0, 8, 24, 255))
    out.save(os.path.join(ART, name + ".png"))


if __name__ == "__main__":
    os.makedirs(ART, exist_ok=True)
    os.makedirs(RENDERS, exist_ok=True)
    pond("table", "pond")
    pond("turned", "pond_turned")
    piece("red", "paddle_red", 64)
    piece("blue", "paddle_blue", 64)
    piece("puck", "puck", 32)
    shadow("paddle_shadow", 64, 20)
    shadow("puck_shadow", 32, 12)
    print("wrote", ART)
