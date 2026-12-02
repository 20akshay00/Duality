# Writes the README banner: the logo as pixel art (32 x 32 cells, as editor/app/editor_logo.cpp) and a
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
