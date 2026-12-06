# Writes the README banner: the logo as pixel art (32 x 32 cells, as editor/widgets/editor_logo.cpp) and a
# pixel wordmark. No packages.   python make_banner.py banner.svg
import sys
G = {
 'd': ["....#","....#",".####","#...#","#...#","#...#",".####",".....","....."],
 'u': [".....",".....","#...#","#...#","#...#","#..##",".##.#",".....","....."],
 'a': [".....",".....",".###.","....#",".####","#...#",".####",".....","....."],
 'l': ["#","#","#","#","#","#","#",".","."],
 'i': ["#",".","#","#","#","#","#",".","."],
 't': [".#..",".#..","####",".#..",".#..",".#..","..##","....","...."],
 'y': [".....",".....","#...#","#...#","#...#","#...#",".####","....#","####."],
}
PINK, CYAN = "#ff74b0", "#57d4e5"
PINK_D, CYAN_D = "#7a2f55", "#22606b"
W, H = 1280, 400
P = 16                      # wordmark pixel size
word = "duality"
x0, y0 = 470, 92
out = []
def rects(color, dx, dy):
    x = x0
    for k, ch in enumerate(word):
        g = G[ch]
        col = color[0] if k < 4 else color[1]
        for r, row in enumerate(g):
            for c, v in enumerate(row):
                if v == '#':
                    out.append(f'<rect x="{x+c*P+dx}" y="{y0+r*P+dy}" width="{P}" height="{P}" fill="{col}"/>')
        x += (len(g[0]) + 1) * P
    return x
rects((PINK_D, CYAN_D), 5, 5)
end = rects((PINK, CYAN), 0, 0)
print("wordmark ends at", end, file=sys.stderr)

import math
# The docs site's images (site/_static/), in pixels at the size they are shown:
#   python make_banner.py --logo logo.svg               the logo alone, 32 x 32 (the favicon)
#   python make_banner.py --lockup light|dark out.svg   logo and wordmark side by side (the sidebar's)
SITE = sys.argv[1] if sys.argv[1] in ("--logo", "--lockup") else None
if SITE == "--logo": sys.argv.pop(1)
if SITE == "--lockup": THEME = sys.argv[2]; del sys.argv[1:3]
N = int(sys.argv[2]) if len(sys.argv) > 2 else 32
def inside_square(x, y):
    ax, ay = abs(x-32), abs(y-32)
    if ax > 29 or ay > 29: return False
    qx, qy = max(ax-14, 0), max(ay-14, 0)
    return qx*qx + qy*qy <= 15*15
def pink_at(x, y):
    t = -math.radians(35); c, s_ = math.cos(t), math.sin(t); S = 34.8/29
    u = 32 + ((x-32)*c - (y-32)*s_)/S; v = 32 + ((x-32)*s_ + (y-32)*c)/S
    L, R = 32-14.5, 32+14.5
    if (u-L)**2 + (v-32)**2 <= 4.5**2: return True
    if (u-R)**2 + (v-32)**2 <= 4.5**2: return False
    curve = 32
    if L-14.5 <= u < 32: curve = 32 - math.sqrt(max(0, 14.5**2 - (u-L)**2))
    elif 32 <= u <= R+14.5: curve = 32 + math.sqrt(max(0, 14.5**2 - (u-R)**2))
    return v < curve
cell = 256 / N
lx, ly = 110, 72
logo_px = []
for layer in ("shadow", "face"):
    for r in range(N):
        for q in range(N):
            x, y = (q+0.5)*64/N, (r+0.5)*64/N
            if not inside_square(x, y): continue
            pk = pink_at(x, y)
            col = (PINK_D if pk else CYAN_D) if layer == "shadow" else (PINK if pk else CYAN)
            d = 5 if layer == "shadow" else 0
            logo_px.append(f'<rect x="{lx+q*cell+d:g}" y="{ly+r*cell+d:g}" width="{cell:g}" height="{cell:g}" fill="{col}"/>')
logo = '<g shape-rendering="crispEdges">' + chr(10).join(logo_px) + '</g>'

def svg_of(pixels, w, h, label):
    """pixels: {(x, y): colour}. One rect per run of a colour along a row."""
    px = []
    for y in range(h):
        x = 0
        while x < w:
            c = pixels.get((x, y)); e = x
            while e < w and pixels.get((e, y)) == c: e += 1
            if c: px.append(f'<rect x="{x}" y="{y}" width="{e-x}" height="1" fill="{c}"/>')
            x = e
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" '
            f'role="img" aria-label="{label}">\n<g shape-rendering="crispEdges">\n' + "\n".join(px) + '\n</g>\n</svg>\n')

def logo_pixels(n, cell, dx=0, dy=0):
    out = {}
    for r in range(n):
        for q in range(n):
            x, y = (q+0.5)*64/n, (r+0.5)*64/n
            if inside_square(x, y):
                for i in range(cell):
                    for j in range(cell):
                        out[(dx+q*cell+i, dy+r*cell+j)] = PINK if pink_at(x, y) else CYAN
    return out

if SITE == "--logo":
    open(sys.argv[1], "w", newline="\n").write(svg_of(logo_pixels(N, 1), N, N, "duality"))
    sys.exit(0)
if SITE == "--lockup":
    # The logo 24 cells of 2 px (48 px); the wordmark in 3 px pixels, its letters above the
    # baseline (7 rows, 21 px) centred on the logo. Light pages get the editor's light-theme
    # pink and cyan for the letters.
    pk, cy = (PINK, CYAN) if THEME == "dark" else ("#d42f7c", "#0b8a9e")
    pixels = logo_pixels(24, 2)
    P3, x, top = 3, 48 + 12, 24 - 21 // 2
    for k, ch in enumerate(word):
        g = G[ch]
        for r, row in enumerate(g):
            for c, v in enumerate(row):
                if v == '#':
                    for i in range(P3):
                        for j in range(P3):
                            pixels[(x + c*P3 + i, top + r*P3 + j)] = pk if k < 4 else cy
        x += (len(g[0]) + 1) * P3
    open(sys.argv[1], "w", newline="\n").write(svg_of(pixels, x - P3, 48, "duality"))
    sys.exit(0)

svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" role="img" aria-label="duality: a general purpose game engine for the Nintendo DS">
<defs>
  <pattern id="grid" width="16" height="16" patternUnits="userSpaceOnUse">
    <path d="M16 0H0V16" fill="none" stroke="#ffffff" stroke-opacity="0.035"/>
  </pattern>
  <linearGradient id="glow" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="{PINK}" stop-opacity="0.10"/>
    <stop offset="0.5" stop-color="{PINK}" stop-opacity="0"/>
    <stop offset="0.5" stop-color="{CYAN}" stop-opacity="0"/>
    <stop offset="1" stop-color="{CYAN}" stop-opacity="0.10"/>
  </linearGradient>
</defs>
<rect width="{W}" height="{H}" rx="24" fill="#131217"/>
<rect width="{W}" height="{H}" rx="24" fill="url(#grid)"/>
<rect width="{W}" height="{H}" rx="24" fill="url(#glow)"/>
{logo}
<g shape-rendering="crispEdges">
{chr(10).join(out)}
</g>
<text x="{x0}" y="306" font-family="'IBM Plex Sans','Segoe UI',system-ui,sans-serif" font-size="30" font-weight="600" fill="#ebe8f1">A general purpose game engine for the Nintendo DS</text>
</svg>
'''
open(sys.argv[1], "w", newline="\n").write(svg)
