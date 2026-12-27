"""check_notes: every file or folder an AGENTS.md names in backticks still exists (tools/test.sh runs it).

    python tools/check_notes.py        exit 1 when a note names a path that is gone

Beside each AGENTS.md is a CLAUDE.md that only imports it (docs/agents-plan.md, Decisions): a missing one,
or one with text of its own, fails too, so the two can't drift apart.

A path is a backticked word with a / or a source extension. Notes name things relative to their sentence,
so a word passes when some file or folder in the repo ends with it (with or without the extension).
Placeholders in capitals (NAME, GAME), build outputs and machine paths are skipped. Catches a note going
stale after a rename or a deletion.
"""

import os
import re
import sys

IMPORT = "@AGENTS.md\n"  # all a CLAUDE.md holds

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
TICKED = re.compile(r"`([^`\s]+)`")
EXTENSIONS = (".h", ".cpp", ".py", ".md", ".html", ".mk", ".cmd", ".sh", ".json")
# Placeholders (NAME), build outputs, globs, "duality/...", "///", a bare ".cmd", "vector2/3/4",
# absolute paths on the machine (C:/msys64).
SKIP = re.compile(r'[A-Z]{3,}|build/|\.\.|^\.|^/|\d/\d|[*{<"]|^[A-Za-z]:')


def looks_like_path(word):
    word = word.rstrip(".,;:)").replace("\\", "/")
    if SKIP.search(word) or "::" in word or "(" in word:
        return None
    return word if ("/" in word or word.endswith(EXTENSIONS)) else None


def tracked_names():
    """Every file and folder (no build output) as '/'-led paths, files also without their extension."""
    files = []
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if not d.startswith(".") and d not in ("build", "node_modules")]
        rel = os.path.relpath(dirpath, ROOT).replace(os.sep, "/")
        files += [name if rel == "." else f"{rel}/{name}" for name in filenames]
    names = set()
    for f in files:
        names.add("/" + f)
        names.add("/" + os.path.splitext(f)[0])
        parts = f.split("/")
        for i in range(1, len(parts)):
            names.add("/" + "/".join(parts[:i]))
    return names


def exists(word, names):
    """Some path ends with the word (notes name things relative to their sentence)."""
    tail = "/" + word.rstrip("/")
    return any(n.endswith(tail) for n in names)


def import_problems(names):
    """Each CLAUDE.md that isn't the import of an AGENTS.md beside it, and each AGENTS.md without one."""
    problems = []
    folders = {n.rsplit("/", 1)[0] for n in names if n.endswith(("/AGENTS.md", "/CLAUDE.md"))}
    for folder in sorted(folders):
        where = folder[1:] + "/" if folder else ""
        if folder + "/AGENTS.md" not in names:
            problems.append(f"{where}CLAUDE.md: no AGENTS.md beside it (notes go in AGENTS.md)")
        elif folder + "/CLAUDE.md" not in names:
            problems.append(f"{where}AGENTS.md: no CLAUDE.md beside it (one line: @AGENTS.md)")
        else:
            with open(os.path.join(ROOT, where, "CLAUDE.md"), encoding="utf-8") as f:
                if f.read() != IMPORT:
                    problems.append(f"{where}CLAUDE.md: holds more than the line @AGENTS.md (notes go in AGENTS.md)")
    return problems


def main():
    names = tracked_names()
    notes = [n for n in names if n.endswith("/AGENTS.md")]
    stale = []
    for note in sorted(notes):
        path = os.path.join(ROOT, note[1:])
        with open(path, encoding="utf-8") as f:
            for n, line in enumerate(f, 1):
                for m in TICKED.finditer(line):
                    word = looks_like_path(m.group(1))
                    if word and not exists(word, names):
                        stale.append(f"{note[1:]}:{n}: `{word}` does not exist")
    imports = import_problems(names)
    for s in stale + imports:
        print(s)
    if stale:
        print(f"check_notes: {len(stale)} stale path(s) in AGENTS.md notes: fix them in the same change")
    if stale or imports:
        return 1
    print("check_notes: the notes' paths exist")
    return 0


if __name__ == "__main__":
    sys.exit(main())
