# Writes the README's feature grid as a picture (features.png): GitHub draws lines around every table
# cell and strips the styles that would remove them. The grid is laid out as HTML and photographed by
# a headless Chrome (or Edge) at twice the size, for sharp text.
#   python make_features.py [path to chrome.exe]
import os, subprocess, sys, tempfile

FEATURES = [
    ("editor",   "A full editor",        "Scene tree, 2D and 3D views, inspector, animation, dialogue and data editors, built-in docs"),
    ("scene",    "Scenes and signals",   "Node tree, scene files, instances, signals, groups, tweens, timers"),
    ("screens",  "Dual-screen layouts",  "One world across both screens, or a separate scene on each"),
    ("2d",       "2D hardware",          "Sprites, tile maps, mode 7, windows, scanline effects, particles, paths, Aseprite import"),
    ("3d",       "3D <i>(in progress)</i>", "Meshes, lights, skeletal animation, particles, sky, shadow volumes"),
    ("physics",  "Physics",              "Character, static and area bodies, raycasts, collision layers, navigation"),
    ("gui",      "GUI and text",         "Pixel-font labels, buttons, sliders, containers, on-screen keyboard"),
    ("sound",    "Sound",                "Music, effects, streamed music, microphone input"),
    ("dialogue", "Dialogue",             "Conversations written in ink, with ready-made dialogue boxes"),
    ("data",     "Game data",            "Data tables, items, flags and translations"),
    ("pchost",   "PC host",              "Runs and debugs the game on the desktop through a model of the DS"),
    ("wifi",     "Play on a DSi",        "Send the game to a DSi over Wi-Fi straight from the editor"),
]
# Rows have a fixed height (three lines of text at most), so the picture's height is known in advance.
WIDTH, ROW, GAP, PAD = 1280, 196, 12, 12
HEIGHT = 2 * PAD + 4 * ROW + 3 * GAP

here = os.path.dirname(os.path.abspath(__file__))
nobreak = lambda text: text.replace("-", "\u2011")  # hyphens that never break a line
cells = "\n".join(
    f'<div class="cell"><img src="file:///{here}/icons/{icon}.png"><b>{nobreak(title)}</b><span>{nobreak(text)}</span></div>'
    for icon, title, text in FEATURES)
page = f"""<!DOCTYPE html><html><head><meta charset="utf-8"><style>
html, body {{ margin: 0; background: transparent; }}
.grid {{ width: {WIDTH}px; box-sizing: border-box; padding: {PAD}px; background: #131217; border-radius: 16px;
        display: grid; grid-template-columns: repeat(3, 1fr); grid-auto-rows: {ROW}px; gap: {GAP}px;
        font-family: "Segoe UI", Helvetica, Arial, sans-serif; }}
.cell {{ display: flex; flex-direction: column; align-items: center; justify-content: center; text-align: center;
        background: #1c1b22; border-radius: 10px; padding: 0 20px; }}
img {{ width: 48px; height: 48px; image-rendering: pixelated; margin-bottom: 12px; }}
b {{ color: #ebe8f1; font-size: 22px; font-weight: 600; margin-bottom: 6px; }}
b i {{ font-weight: 400; color: #a29dae; }}
span {{ color: #a29dae; font-size: 17px; line-height: 1.4; }}
</style></head><body><div class="grid">
{cells}
</div></body></html>"""

chrome = sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files\Google\Chrome\Application\chrome.exe"
with tempfile.TemporaryDirectory() as tmp:
    html = os.path.join(tmp, "features.html")
    open(html, "w", encoding="utf-8").write(page)
    subprocess.run([chrome, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--allow-file-access-from-files",
                    "--force-device-scale-factor=2", "--default-background-color=00000000",
                    f"--window-size={WIDTH},{HEIGHT}", f"--screenshot={os.path.join(here, 'features.png')}",
                    "file:///" + html.replace("\\", "/")], check=True, capture_output=True)
