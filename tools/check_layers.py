"""check_layers: keeps duality's layering and folder sizes honest, and shows the include graph.

    python tools/check_layers.py                    check (tools/test.sh runs this); exit 1 on a violation
    python tools/check_layers.py --graph            includes between the top layers, with counts
    python tools/check_layers.py --graph PREFIX     includes between PREFIX's subfolders and files, what
                                                    they use outside PREFIX, and who uses PREFIX
    python tools/check_layers.py --why A B          the include lines from folder/file A into B

Rules (edit the tables below; CLAUDE.md "Keeping it navigable" explains them):
- LAYERS: a file may include its own layer or a lower one, never a higher one. Layers on one rank are
  siblings: they may not include each other.
- ORDERS: inside a folder, its subfolders' order; a subfolder includes only itself and earlier ones.
- A folder holding more than FOLDER_LIMIT code files directly gets a warning (split it by subsystem).
Tests, examples and third-party code are not checked (they may include anything).
"""

import os
import re
import sys
from collections import Counter, defaultdict

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

# Top layers by rank, lowest first. A path's layer is the longest prefix listed here.
LAYERS = {
    "duality/core": 0,
    "link/protocol.h": 0,  # the Wi-Fi link's message format: plain data both ends include
    "duality/platform": 1,
    "duality/render": 2,
    "duality/audio": 2,
    "duality/save": 2,
    "duality/nodes": 3,
    "duality": 4,  # files directly in duality/: app (the main loop), frame_watch
    "link": 4,
    "duality/tools": 5,
    "editor": 6,
    "duality/platform/nds/main.cpp": 7,  # program entry points start the app: the top
    "duality/platform/pc/main.cpp": 7,
}

# Subfolder order inside a folder, lowest first.
ORDERS = {
    "duality/core/math": ["scalar", "linalg", "geometry"],
}

# Known exceptions: (from-prefix, to-prefix, why). Keep this short; each entry is a debt.
ALLOWED = [
    # Found 2026-12-06; to clear in the platform/pc reorg. The PC host's tooling sits in platform/pc but
    # reads the node tree: it belongs in a layer above nodes.
    ("duality/platform/pc/monitor/", "duality/", "resource monitor reads nodes, render, audio"),
    ("duality/platform/pc/scene_files.cpp", "duality/", "hot-loads scenes through nodes/io and tools"),
    ("duality/platform/pc/platform.cpp", "duality/", "F5 restart, F2 shape overlay: app::stage, nodes"),
    ("duality/platform/pc/audio.cpp", "duality/audio/", "PC mixer reads audio::bank and PsgChannel"),
    # To clear in the render/ reorg: hardware texture formats and texture memory books, used by the PC's
    # model of the 3D engine, probably belong in platform/.
    ("duality/platform/pc/rendering_engine.cpp", "duality/render/", "texel_format, texture_memory"),
    ("duality/platform/pc/texture_sampler.cpp", "duality/render/texel_format.h", "texel_format"),
]

FOLDER_LIMIT = 25
SCANNED = ["duality", "editor", "link"]
SKIPPED = ["duality/third_party", "duality/build"]
CODE = (".h", ".hpp", ".cpp", ".c")
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def code_files():
    for top in SCANNED:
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
    sizes = Counter(os.path.dirname(p) for p in code_files())
    for folder, n in sorted(sizes.items()):
        if n > FOLDER_LIMIT:
            print(f"warning: {folder} holds {n} code files (limit {FOLDER_LIMIT}): split it by subsystem")
    if errors:
        print(f"check_layers: {len(errors)} include(s) against the layers (tools/check_layers.py)")
        return 1
    print("check_layers: includes follow the layers")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
