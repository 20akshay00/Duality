"""check_spacing: the editor's gaps and paddings come from editor/widgets/editor_metrics.h (tools/test.sh runs it).

    python tools/check_spacing.py      exit 1 when a SameLine gap or a pushed padding or spacing holds a number

A number there is pixels at 100 % that doesn't follow the UI scale, or a size off the 4 px grid. Zero (things
touching) is allowed. Fix: use or add a function in editor_metrics.h.
"""

import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
EDITOR = os.path.join(ROOT, "editor")
METRICS = os.path.join(EDITOR, "widgets", "editor_metrics.h")
CALL = re.compile(r"\bSameLine\(|\bPushStyleVar\(\s*ImGuiStyleVar_\w*(?:Padding|Spacing)\b")
NUMBER = re.compile(r"(?<![\w.])(\d+\.?\d*|\.\d+)f?(?![\w.])")


def arguments(text, open_paren):
    """The text between the parenthesis at open_paren and its match."""
    depth = 0
    for i in range(open_paren, len(text)):
        depth += {"(": 1, ")": -1}.get(text[i], 0)
        if depth == 0:
            return text[open_paren + 1:i]
    return text[open_paren + 1:]


def problems(path):
    text = open(path, encoding="utf-8").read()
    for m in CALL.finditer(text):
        args = arguments(text, text.index("(", m.start()))
        if m.group(0).startswith("SameLine"):
            parts = args.split(",", 1)
            args = parts[1] if len(parts) > 1 else ""  # the first is a position, not a gap
        bare = [n for n in NUMBER.findall(args) if float(n) != 0]
        if bare:
            line = text.count("\n", 0, m.start()) + 1
            yield f"{os.path.relpath(path, ROOT)}:{line}: {' '.join(bare)} in {m.group(0).split('(')[0]}: {args.strip()}"


def main():
    found = []
    for dirpath, _, filenames in os.walk(EDITOR):
        for name in filenames:
            path = os.path.join(dirpath, name)
            if name.endswith((".h", ".cpp")) and os.path.normpath(path) != METRICS:
                found += problems(path)
    for p in sorted(found):
        print(p)
    if found:
        print(f"check_spacing: {len(found)} spacing numbers outside editor/widgets/editor_metrics.h")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
