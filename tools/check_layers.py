"""check_layers: keeps duality's layering and folder sizes honest, and shows the include graph.

    python tools/check_layers.py                    check (tools/test.sh runs this); exit 1 on a violation
    python tools/check_layers.py --graph            includes between the top layers, with counts
    python tools/check_layers.py --graph PREFIX     includes between PREFIX's subfolders and files, what
                                                    they use outside PREFIX, and who uses PREFIX
    python tools/check_layers.py --why A B          the include lines from folder/file A into B

Rules (edit the tables below; AGENTS.md "Keeping it navigable" explains them):
- LAYERS: a file may include its own layer or a lower one, never a higher one. Layers on one rank are
  siblings: they may not include each other.
- ORDERS: inside a folder, its subfolders' order; a subfolder includes only itself and earlier ones.
- A folder holding more than FOLDER_LIMIT code files directly fails the check (split it by subsystem).
  Test folders count too (split them as their sources are split).
The includes of tests, examples and third-party code are not checked (they may include anything).
"""

import os
import re
import sys
from collections import Counter, defaultdict

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

# Top layers by rank, lowest first. A path's layer is the longest prefix listed here.
LAYERS = {
    "duality/core": 0,
    "remote_run/protocol.h": 0,  # the Wi-Fi link's message format: plain data both ends include
    "duality/platform": 1,
    "duality/render": 2,
    "duality/audio": 2,
    "duality/save": 2,
    "duality/story": 2,  # ink stories the engine holds (the vendored inkcpp below it)
    "duality/translation": 2,  # the game's strings in the current language (stories pick theirs through it)
    "duality/items": 2,  # the item table and ItemBag: plain data over core
    "duality/flags": 2,  # the flag table and GameFlags: plain data over core
    "duality/nodes": 3,
    "duality": 4,  # files directly in duality/: app (the main loop), frame_watch, input_replay
    "remote_run": 4,
    "duality/asset_pipeline": 5,
    "duality/pc_tools": 6,  # the PC host's monitor and scene reloading; platform/pc calls it through hooks
    "editor": 7,
    "duality/platform/nds/main.cpp": 8,  # program entry points start the app: the top
    "duality/platform/pc/main.cpp": 8,
}

# Subfolder order inside a folder, lowest first.
ORDERS = {
    # navigation is plain integer code (grid search); it needs nothing above the loose headers.
    "duality/core": ["math", "memory", "input", "navigation"],
    "duality/core/math": ["scalar", "linalg", "geometry"],
    # three_d is the 3D hardware's interface (commands, texture formats), which both platforms implement.
    # nds and pc don't include each other; their order here is arbitrary.
    "duality/platform": ["three_d", "nds", "pc"],
    # 2d and 3d don't include each other; their order here is arbitrary.
    "duality/render": ["text", "textures", "2d", "3d"],
    # physics and effects don't include each other; their order here is arbitrary.
    # navigation steers physics bodies around tile maps: above both.
    "duality/nodes/2d": ["canvas", "text", "physics", "effects", "navigation", "paths", "particles"],
    # navigation steers a CharacterBody3D: above physics. paths, sprites and skeleton include only node3d.h;
    # their order here is arbitrary.
    "duality/nodes/3d": ["physics", "navigation", "paths", "sprites", "skeleton"],
    # containers lay out the loose controls (control.h); nothing loose includes them.
    "duality/nodes/gui": ["containers"],
    # sound, fonts, maps and models don't include each other; their order here is arbitrary.
    # strings bakes its text with fonts' markup_baker and latin1_text; scenes checks Label keys against it.
    "duality/asset_pipeline": ["project", "tables", "stories", "source_code", "art", "sound", "fonts", "maps", "models", "navigation",
                               "strings", "scenes"],
    # tree_edits and value_edits don't include each other; their order here is arbitrary. animation_file
    # stands alone (no scene in it).
    "editor/document": ["animation_file", "scene_queries", "undo", "tree_edits", "value_edits", "open_scenes"],
    # The log sits below project/ (its builds write to it); widgets above it (icons read the type catalog).
    "editor": ["document", "output_log", "project", "widgets", "canvas", "panels", "app"],
    # project_list, game_folder, node_types, builds, stories and strings don't include each other; their order here is arbitrary.
    "editor/project": ["project_list", "game_folder", "node_types", "builds", "stories", "strings"],
    # source_tab and view_2d don't include each other; view_3d reuses view_2d's CanvasPoint.
    # canvas_panel.h, loose at the top, puts the tabs together.
    "editor/canvas": ["preview", "source_tab", "view_2d", "view_3d"],
    # scene, assets, output, story and strings don't include each other; their order here is arbitrary.
    "editor/panels": ["scene", "assets", "output", "story", "strings"],
}

# Known exceptions: (from-prefix, to-prefix, why). Keep this short; each entry is a debt.
ALLOWED = []

FOLDER_LIMIT = 25
SCANNED = ["duality", "editor", "remote_run"]
SIZE_ONLY = ["tests"]  # folder sizes checked, includes not: a test may include anything
SKIPPED = ["duality/third_party", "duality/build"]
CODE = (".h", ".hpp", ".cpp", ".c")
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def code_files(tops=SCANNED):
    for top in tops:
        for dirpath, dirnames, filenames in os.walk(os.path.join(ROOT, top)):
            rel = os.path.relpath(dirpath, ROOT).replace(os.sep, "/")
            dirnames[:] = [d for d in dirnames if not d.startswith(".") and d != "build"
                           and f"{rel}/{d}" not in SKIPPED]
            for name in filenames:
                if name.endswith(CODE):
                    yield f"{rel}/{name}"


def includes_of(path):
    """(line number, included repo path) for each include that names a file in the repo."""
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
        text = f.read()
    here = os.path.dirname(path)
    for m in INCLUDE.finditer(text):
        target = m.group(1)
        for candidate in (target, os.path.normpath(os.path.join(here, target)).replace(os.sep, "/")):
            if os.path.isfile(os.path.join(ROOT, candidate)):
                yield text.count("\n", 0, m.start()) + 1, candidate
                break


def longest_prefix(path, prefixes):
    best = None
    for p in prefixes:
        if (path == p or path.startswith(p + "/")) and (best is None or len(p) > len(best)):
            best = p
    return best


def violation(src, dst):
    """Why src may not include dst, or None."""
    for a, b, _ in ALLOWED:
        if src.startswith(a) and dst.startswith(b):
            return None
    ls, ld = longest_prefix(src, LAYERS), longest_prefix(dst, LAYERS)
    if ls and ld and ls != ld:
        if LAYERS[ld] > LAYERS[ls]:
            return f"{ls} (rank {LAYERS[ls]}) includes the higher {ld} (rank {LAYERS[ld]})"
        if LAYERS[ld] == LAYERS[ls]:
            return f"siblings {ls} and {ld} include each other"
    for folder, order in ORDERS.items():
        if src.startswith(folder + "/") and dst.startswith(folder + "/"):
            s, d = src[len(folder) + 1:].split("/")[0], dst[len(folder) + 1:].split("/")[0]
            if s in order and d in order and order.index(d) > order.index(s):
                return f"{folder}: {s} includes the later {d} (order: {' -> '.join(order)})"
    return None


def graph_node(path, prefix):
    """The node a path belongs to in a graph of `prefix` (None: outside it)."""
    if prefix is None:
        return longest_prefix(path, LAYERS) or path.split("/")[0]
    if not path.startswith(prefix + "/"):
        return None
    rest = path[len(prefix) + 1:].split("/")
    return rest[0] + ("/" if len(rest) > 1 else "")


def show_graph(edges, prefix):
    inside, out, users = Counter(), Counter(), Counter()
    for src, _, dst in edges:
        a, b = graph_node(src, prefix), graph_node(dst, prefix)
        if prefix is None:
            if a != b:
                inside[a, b] += 1
        elif a and b and a != b:
            inside[a, b] += 1
        elif a and not b:
            out[a, longest_prefix(dst, list(LAYERS) + list(ORDERS)) or dst] += 1
        elif b and not a:
            users[longest_prefix(src, LAYERS) or src.split("/")[0], b] += 1
    for title, counter in (("includes", inside), ("uses outside", out), ("used by", users)):
        if counter:
            print(f"{title}:")
            for (a, b), n in sorted(counter.items()):
                print(f"  {a} -> {b}  ({n})" if title != "used by" else f"  {b} <- {a}  ({n})")


def main(argv):
    edges = [(src, line, dst) for src in code_files() for line, dst in includes_of(src)]
    if argv[:1] == ["--graph"]:
        show_graph(edges, argv[1].rstrip("/") if len(argv) > 1 else None)
        return 0
    if argv[:1] == ["--why"] and len(argv) == 3:
        for src, line, dst in edges:
            if src.startswith(argv[1]) and dst.startswith(argv[2]):
                print(f"{src}:{line}: {dst}")
        return 0

    errors = [(src, line, dst, why) for src, line, dst in edges if (why := violation(src, dst))]
    for src, line, dst, why in errors:
        print(f"{src}:{line}: includes {dst}: {why}")
    sizes = Counter(os.path.dirname(p) for p in code_files(SCANNED + SIZE_ONLY))
    too_big = [(folder, n) for folder, n in sorted(sizes.items()) if n > FOLDER_LIMIT]
    for folder, n in too_big:
        print(f"{folder}: holds {n} code files (limit {FOLDER_LIMIT}): split it by subsystem (AGENTS.md)")
    if errors:
        print(f"check_layers: {len(errors)} include(s) against the layers (tools/check_layers.py)")
    if errors or too_big:
        return 1
    print("check_layers: includes follow the layers")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
