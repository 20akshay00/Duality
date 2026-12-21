# Writes the README section banners (section-*.svg): a pixel-font heading on a dark strip, in the
# main banner's style. No packages.   python make_sections.py .
import sys, os
R = lambda *rows: list(rows) + ["." * len(rows[0])] * (9 - len(rows))
G = {
 'a': R(".....",".....",".###.","....#",".####","#...#",".####"),
 'b': R("#....","#....","####.","#...#","#...#","#...#","####."),
 'c': R(".....",".....",".####","#....","#....","#....",".####"),
 'd': R("....#","....#",".####","#...#","#...#","#...#",".####"),
 'e': R(".....",".....",".###.","#...#","#####","#....",".####"),
 'f': R("..##",".#..","####",".#..",".#..",".#..",".#.."),
 'g': [".....",".....",".####","#...#","#...#","#...#",".####","....#","####."],
 'h': R("#....","#....","####.","#...#","#...#","#...#","#...#"),
 'i': R("#",".","#","#","#","#","#"),
 'j': ["..#","...","..#","..#","..#","..#","..#","..#","##."],
 'k': R("#...","#...","#..#","#.#.","##..","#.#.","#..#"),
 'l': R("#","#","#","#","#","#","#"),
 'm': R(".....",".....","####.","#.#.#","#.#.#","#.#.#","#.#.#"),
 'n': R(".....",".....","####.","#...#","#...#","#...#","#...#"),
 'o': R(".....",".....",".###.","#...#","#...#","#...#",".###."),
 'p': [".....",".....","####.","#...#","#...#","#...#","####.","#....","#...."],
 'q': [".....",".....",".####","#...#","#...#","#...#",".####","....#","....#"],
 'r': R("....","....","#.##","##..","#...","#...","#..."),
 's': R(".....",".....",".####","#....",".###.","....#","####."),
 't': R(".#..",".#..","####",".#..",".#..",".#..","..##"),
 'u': R(".....",".....","#...#","#...#","#...#","#..##",".##.#"),
 'v': R(".....",".....","#...#","#...#","#...#",".#.#.","..#.."),
 'w': R(".....",".....","#...#","#.#.#","#.#.#","#.#.#",".#.#."),
 'x': R(".....",".....","#...#",".#.#.","..#..",".#.#.","#...#"),
 'y': [".....",".....","#...#","#...#","#...#","#...#",".####","....#","####."],
 'z': R(".....",".....","#####","...#.","..#..",".#...","#####"),
 ' ': R("..","..",".."),
 '2': R(".###.","#...#","....#","...#.","..#..",".#...","#####"),
 '3': R("####.","....#","....#",".###.","....#","....#","####."),
 '-': R("...","...","...","...","###","...","..."),
}
PINK, CYAN = "#ff74b0", "#57d4e5"
PINK_D, CYAN_D = "#7a2f55", "#22606b"
W, H, P = 1280, 96, 6

def heading(text, x0, y0, face, shadow):
    out = []
    for color, d in ((shadow, 3), (face, 0)):
        x = x0
        for ch in text:
            g = G[ch]
            for r, row in enumerate(g):
                for c, v in enumerate(row):
                    if v == '#':
                        out.append(f'<rect x="{x + c*P + d}" y="{y0 + r*P + d}" width="{P}" height="{P}" fill="{color}"/>')
            x += (len(g[0]) + 1) * P
    return out

def banner(text, pink):
    face, shadow = (PINK, PINK_D) if pink else (CYAN, CYAN_D)
    rects = heading(text, 48, 27, face, shadow)
    # a small two-screen mark at the left: pink above cyan, like the console
    mark = [f'<rect x="48" y="27" width="30" height="19" fill="{PINK}"/>',
            f'<rect x="48" y="50" width="30" height="19" fill="{CYAN}"/>']
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" role="img" aria-label="{text}">
<defs>
  <pattern id="grid" width="6" height="6" patternUnits="userSpaceOnUse">
    <path d="M6 0H0V6" fill="none" stroke="#ffffff" stroke-opacity="0.035"/>
  </pattern>
  <linearGradient id="glow" x1="0" y1="0" x2="1" y2="0">
    <stop offset="0" stop-color="{face}" stop-opacity="0.14"/>
    <stop offset="0.6" stop-color="{face}" stop-opacity="0"/>
  </linearGradient>
</defs>
<rect width="{W}" height="{H}" rx="16" fill="#131217"/>
<rect width="{W}" height="{H}" rx="16" fill="url(#grid)"/>
<rect width="{W}" height="{H}" rx="16" fill="url(#glow)"/>
<g shape-rendering="crispEdges">
{chr(10).join(rects)}
</g>
</svg>
'''

if __name__ == "__main__":
    out_dir = sys.argv[1]
    for i, (name, text) in enumerate([("features", "features"), ("start", "getting started"),
                                      ("ai", "ai disclosure"), ("before", "before duality"),
                                      ("license", "license")]):
        open(os.path.join(out_dir, f"section-{name}.svg"), "w", newline="\n").write(banner(text, i % 2 == 0))
