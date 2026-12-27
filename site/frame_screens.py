"""A PC host capture (--capture: 256x384, both screens touching) made into a picture for the site.

    py site/frame_screens.py CAPTURE.png OUT.png                  both screens, with a gap for the hinge
    py site/frame_screens.py CAPTURE.png OUT.png --screen bottom  one screen

The gap is transparent, so the page's stylesheet colours it for light and dark (.ds-screens in
_static/site.css, which also draws the border). In a page: ![What it shows](images/OUT.png){.ds-screens}

Needs Pillow (py -m pip install pillow), as the examples' make_art.py scripts do.
"""

import argparse

from PIL import Image

WIDTH, HEIGHT = 256, 192
HINGE = 10  # pixels between the screens


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("capture")
    ap.add_argument("out")
    ap.add_argument("--screen", choices=["both", "top", "bottom"], default="both")
    args = ap.parse_args()

    shot = Image.open(args.capture).convert("RGBA")
    if shot.size != (WIDTH, 2 * HEIGHT):
        ap.error(f"{args.capture} is {shot.width}x{shot.height}; a capture of both screens is {WIDTH}x{2 * HEIGHT}")
    top = shot.crop((0, 0, WIDTH, HEIGHT))
    bottom = shot.crop((0, HEIGHT, WIDTH, 2 * HEIGHT))
    if args.screen == "both":
        picture = Image.new("RGBA", (WIDTH, 2 * HEIGHT + HINGE), (0, 0, 0, 0))
        picture.paste(top, (0, 0))
        picture.paste(bottom, (0, HEIGHT + HINGE))
    else:
        picture = (top if args.screen == "top" else bottom).convert("RGB")
    picture.save(args.out, optimize=True)


if __name__ == "__main__":
    main()
