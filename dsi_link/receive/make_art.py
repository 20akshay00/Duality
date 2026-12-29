"""Writes dlreceive's art (python make_art.py [LOGO_ICON_EXE]; no packages needed).

The look takes its cue from the DSi's own system screens (light grey, faint stripes, white
rounded cards, blue accents) but every pixel is drawn here: no Nintendo art. Layout numbers are
shared with scenes/receiver.scene.json: change both together.

    art/top.png, art/bottom.png       the screens' backgrounds (Background2D, 256x192)
    art/bar_left|middle|right.png     a third of the progress bar each (TextureProgressBar)
    art/focus.png                     half of the ring round the focused button (mirrored for the other)
    art/logo.png                      the duality logo, 32x32, from tools/logo_icon (editor/widgets/editor_logo)
    icon.png                          the same, as the ROM's icon in the DSi's menu (project.json)
    fonts/code.bdf                    large digits for the pairing code (fonts/code.font.json)

The logo comes from the one definition of it, through tools/logo_icon --png (built by the editor's
build as build/editor/logo_icon.exe; give another path as the argument).
"""
import os
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art")
FONTS = os.path.join(HERE, "fonts")
CLEAR = (0, 0, 0, 0)

# The palette, by role.
PAGE = (230, 232, 236)        # the background
STRIPE = (238, 240, 243)      # its faint stripes
HEADER_TOP = (255, 255, 255)  # the top screen's header, a gradient down to HEADER_BOTTOM
HEADER_BOTTOM = (241, 243, 246)
RULE = (196, 201, 210)        # lines and card borders
CARD = (255, 255, 255)
SHADOW = (210, 213, 219)
BLUE = (47, 143, 224)         # the accent
BLUE_LIGHT = (110, 184, 245)
BLUE_DARK = (32, 108, 190)
TRACK = (217, 221, 228)       # the empty progress bar
KEY_GREY = (236, 238, 241)    # the Quit button, a gradient down to KEY_GREY_LOW
KEY_GREY_LOW = (214, 218, 224)

# Layout (screen pixels; the bottom screen's are its own, 0..191).
TOP_CARD = (16, 50, 240, 134)     # the pairing code
INFO_CARD = (16, 142, 240, 186)   # address, Wi-Fi
BUILD_CARD = (8, 8, 248, 76)      # the build arriving or the last one
TRACK_BOX = (32, 38, 224, 50)     # the progress bar's track: three 64-pixel thirds
EVENTS_CARD = (8, 84, 248, 154)   # the newest events
RUN_KEY = (12, 160, 124, 186)     # buttons (their nodes are centred on these boxes)
QUIT_KEY = (132, 160, 244, 186)


def write_png(path, width, height, pixel):
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            p = pixel(x, y)
            rows.extend(p if len(p) == 4 else p + (255,))
    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)
    print("wrote %s (%dx%d)" % (os.path.relpath(path, HERE), width, height))


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def inside_rounded(x, y, box, radius):
    """Pixel (x, y) inside the box (x0, y0, x1, y1; x1, y1 excluded) with rounded corners."""
    x0, y0, x1, y1 = box
    if not (x0 <= x < x1 and y0 <= y < y1):
        return False
    cx = min(max(x + 0.5, x0 + radius), x1 - radius)
    cy = min(max(y + 0.5, y0 + radius), y1 - radius)
    return (x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= radius * radius


def shrink(box, by):
    return (box[0] + by, box[1] + by, box[2] - by, box[3] - by)


def page(x, y):
    return STRIPE if y % 4 < 2 else PAGE


def card(x, y, box, under, radius=8):
    """A white card with a 1-pixel border and a soft shadow below; `under` where it isn't."""
    if inside_rounded(x, y, box, radius):
        return CARD if inside_rounded(x, y, shrink(box, 1), radius - 1) else RULE
    shadow = (box[0] + 1, box[1] + 2, box[2] + 1, box[3] + 2)
    if inside_rounded(x, y, shadow, radius):
        return SHADOW
    return under


def top(x, y):
    if y < 40:  # the header
        return RULE if y == 39 else mix(HEADER_TOP, HEADER_BOTTOM, y / 38)
    under = page(x, y)
    for box in (TOP_CARD, INFO_CARD):
        if box[0] - 1 <= x < box[2] + 2 and box[1] - 1 <= y < box[3] + 3:
            return card(x, y, box, under)
    return under


def key(x, y, box, high, low, edge):
    """A rounded button face: a gradient from `high` to `low`, a 1-pixel `edge`."""
    if not inside_rounded(x, y, box, 6):
        return None
    if not inside_rounded(x, y, shrink(box, 1), 5):
        return edge
    return mix(high, low, (y - box[1]) / (box[3] - box[1]))


def bottom(x, y):
    under = page(x, y)
    for box in (RUN_KEY, QUIT_KEY):
        face = key(x, y, box, BLUE_LIGHT, BLUE, BLUE_DARK) if box == RUN_KEY else key(x, y, box, KEY_GREY, KEY_GREY_LOW, RULE)
        if face:
            return face
        shadow = (box[0], box[1] + 2, box[2], box[3] + 2)
        if inside_rounded(x, y, shadow, 6):
            return SHADOW
    for box in (BUILD_CARD, EVENTS_CARD):
        if box[0] - 1 <= x < box[2] + 2 and box[1] - 1 <= y < box[3] + 3:
            c = card(x, y, box, under)
            if box == BUILD_CARD and inside_rounded(x, y, TRACK_BOX, 6):
                return TRACK
            return c
    return under


def bar_piece(name, round_left, round_right):
    """A third of the progress bar, 64x32 (a sprite size), the bar in rows 10..21: the track's rows."""
    width = TRACK_BOX[2] - TRACK_BOX[0]
    left = 0 if round_left else -width  # the bar's box in this piece's pixels
    right = 64 if round_right else 64 + width
    box = (left, 10, right, 22)
    def pixel(x, y):
        if not inside_rounded(x, y, box, 6):
            return CLEAR
        return mix(BLUE_LIGHT, BLUE_DARK, (y - 10) / 11)
    write_png(os.path.join(ART, name + ".png"), 64, 32, pixel)
    with open(os.path.join(ART, name + ".import.json"), "w", newline="\n") as f:
        f.write('{ "progressFrames": 33, "fill": "LeftToRight" }\n')


def focus_ring():
    """The left half of a 2-pixel ring round a 112x26 button, in a 64x32 image; the right half is
    this one mirrored (scale.x = -1). The ring's open side is the image's right edge."""
    outer = (6, 1, 64 + 50, 31)  # the ring's outer box: 2 pixels outside the 112x26 key
    inner = shrink(outer, 2)
    def pixel(x, y):
        if inside_rounded(x, y, outer, 8) and not inside_rounded(x, y, inner, 6):
            return BLUE
        return CLEAR
    write_png(os.path.join(ART, "focus.png"), 64, 32, pixel)


# Digits for the pairing code, 5x7 cells drawn 4 pixels to a cell: 20x28 glyphs.
DIGITS = {
    "0": ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    "2": ["01110", "10001", "00001", "00010", "00100", "01000", "11111"],
    "3": ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    "4": ["00010", "00110", "01010", "10010", "11111", "00010", "00010"],
    "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    "6": ["00110", "01000", "10000", "11110", "10001", "10001", "01110"],
    "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    "8": ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
    "9": ["01110", "10001", "10001", "01111", "00001", "00010", "01100"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    "?": ["01110", "10001", "00001", "00010", "00100", "00000", "00100"],
}
CELL = 4


def write_code_font():
    glyphs = []
    for char, rows in sorted(DIGITS.items()):
        bitmap = []
        for row in rows:
            bits = "".join(c * CELL for c in row)
            line = "%06X" % (int(bits + "0000", 2))  # 24 bits: the 20 pixels, left-aligned
            bitmap += [line] * CELL
        glyphs.append((ord(char), 5 * CELL, 7 * CELL, bitmap))
    glyphs.append((ord(" "), 0, 0, []))
    out = ["STARTFONT 2.1", "FONT dlreceive-code", "SIZE 28 75 75", "FONTBOUNDINGBOX 20 28 0 0",
           "STARTPROPERTIES 2", "FONT_ASCENT 28", "FONT_DESCENT 0", "ENDPROPERTIES",
           "CHARS %d" % len(glyphs)]
    for code, width, height, bitmap in glyphs:
        out += ["STARTCHAR U+%04X" % code, "ENCODING %d" % code, "SWIDTH 500 0",
                "DWIDTH %d 0" % (5 * CELL + 6), "BBX %d %d 0 0" % (width, height), "BITMAP"] + bitmap + ["ENDCHAR"]
    out.append("ENDFONT")
    with open(os.path.join(FONTS, "code.bdf"), "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print("wrote fonts/code.bdf")


def write_logo(tool):
    if not os.path.exists(tool):
        print("skipped art/logo.png: no %s (build the editor, or pass logo_icon's path)" % tool)
        return
    subprocess.run([tool, "--png", "32", os.path.join(ART, "logo.png")], check=True)
    print("wrote art/logo.png (32x32)")
    # The same picture as the ROM's icon in TWiLight Menu++'s list (project.json's "icon"; ndstool
    # takes a 32x32 PNG of at most 16 colours: the logo has two).
    subprocess.run([tool, "--png", "32", os.path.join(HERE, "icon.png")], check=True)
    print("wrote icon.png (32x32)")


if __name__ == "__main__":
    os.makedirs(ART, exist_ok=True)
    os.makedirs(FONTS, exist_ok=True)
    write_png(os.path.join(ART, "top.png"), 256, 192, top)
    write_png(os.path.join(ART, "bottom.png"), 256, 192, bottom)
    bar_piece("bar_left", True, False)
    bar_piece("bar_middle", False, False)
    bar_piece("bar_right", False, True)
    focus_ring()
    write_code_font()
    write_logo(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "build", "editor", "logo_icon.exe"))
