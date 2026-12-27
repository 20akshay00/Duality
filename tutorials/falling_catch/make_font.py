"""Turns the Alagard font (alagard.ttf, see fonts/README.md) into the BDF file the build reads:

    python make_font.py PATH/alagard.ttf          (needs the Pillow and fonttools packages)

Writes fonts/alagard.bdf here and in ../falling_catch_start. Every glyph is drawn at the font's own
16 pixels, where its outlines are whole pixels, so no shape changes. Only Latin-1 characters are kept.
"""
import os
import sys

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

SIZE = 16
HERE = os.path.dirname(os.path.abspath(__file__))


def glyph(font, char):
    """(advance, left, bottom, rows of bits) of a character, from the pen on the baseline, y up."""
    canvas = Image.new("1", (64, 64), 0)
    draw = ImageDraw.Draw(canvas)
    draw.fontmode = "1"                                    # no smoothing
    draw.text((16, 40), char, font=font, fill=1, anchor="ls")
    advance = round(font.getlength(char))
    box = canvas.getbbox()
    if box is None:
        return advance, 0, 0, []
    x0, y0, x1, y1 = box
    rows = [[canvas.getpixel((x, y)) != 0 for x in range(x0, x1)] for y in range(y0, y1)]
    return advance, x0 - 16, 40 - y1, rows


def main(path):
    present = TTFont(path).getBestCmap()
    font = ImageFont.truetype(path, SIZE)
    codes = [c for c in list(range(32, 127)) + list(range(160, 256)) if c in present]
    lines = ["STARTFONT 2.1", "FONT alagard", "SIZE 16 72 72", "FONTBOUNDINGBOX 16 16 0 -4", "CHARS %d" % len(codes)]
    for code in codes:
        advance, left, bottom, rows = glyph(font, chr(code))
        width = len(rows[0]) if rows else 0
        lines += ["STARTCHAR U+%04X" % code, "ENCODING %d" % code, "SWIDTH %d 0" % (advance * 1000 // SIZE),
                  "DWIDTH %d 0" % advance, "BBX %d %d %d %d" % (width, len(rows), left, bottom), "BITMAP"]
        for row in rows:
            padded = row + [False] * (-len(row) % 8)
            lines.append("".join("%02X" % sum(bit << (7 - i) for i, bit in enumerate(padded[k:k + 8]))
                                 for k in range(0, len(padded), 8)))
        lines.append("ENDCHAR")
    lines += ["ENDFONT", ""]
    for folder in (os.path.join(HERE, "fonts"), os.path.join(HERE, "..", "falling_catch_start", "fonts")):
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, "alagard.bdf"), "w", encoding="ascii", newline="\n") as f:
            f.write("\n".join(lines))
    print("wrote fonts/alagard.bdf: %d characters, missing %s" % (
        len(codes), [chr(c) for c in range(32, 127) if c not in present]))


if __name__ == "__main__":
    main(sys.argv[1])
