"""plain_reference: the engine's class reference as short plain Markdown, for coding agents and offline reading.

    python tools/plain_reference.py --docs build/site/docs.json --registry REGISTRY.json --out reference
    python tools/plain_reference.py --test

The same inputs and text as tools/make_reference.py, whose pages are made for the docs site: styled,
linked, and each member listed twice. Here a member is said once and a type names what it
inherits, so one small file answers a question. The release zips carry the result as reference/
(.github/workflows/build.yml). Generated, never edited.
"""

import argparse
import json
import sys
from pathlib import Path

from make_reference import GROUPS, Site, default_text, number, slug, write_pages


def one_line(entry):
    """An entry's summary and details in one bullet; examples and paragraphs indented under it."""
    parts = [p for p in (entry.get("summary", ""), entry.get("details", "")) if p]
    if not parts:
        return ""
    if len(parts) == 2 and "\n" not in parts[1]:
        return " ".join(parts)
    return "\n\n".join(parts).replace("\n", "\n  ").replace("\n  \n", "\n\n")


def paragraphs(entry):
    return "\n\n".join(p for p in (entry.get("summary", ""), entry.get("details", "")) if p)


def bullet(signature, facts, entry):
    note = f" ({'; '.join(facts)})" if facts else ""
    return f"- `{signature}`{note}: {one_line(entry)}"


class PlainSite(Site):
    def members(self, name):
        """The type's properties, signals, methods and structs (make_reference's type_page splits alike)."""
        t = self.types[name]
        members, code = t.get("members", []), t.get("code", [])
        return ([m for m in members if m["kind"] == "property"], [m for m in members if m["kind"] == "signal"],
                [m for m in members if m["kind"] == "method"] + [c for c in code if not self.in_struct(name, c)],
                [c for c in code if self.in_struct(name, c)])

    def property_bullet(self, t, prop, reg):
        kind = reg.get("enum") if reg.get("type") == "enum" else reg.get("type")
        default = default_text(reg)
        head = f"{kind} {prop['name']}" + (f" = {default}" if default else "") if kind else prop.get("signature", prop["name"])
        facts = []
        rng = (prop.get("hints") or {}).get("range")
        if rng:
            facts.append(f"{number(rng[0])} to {number(rng[1])}")
        if reg.get("enum") in self.enums:
            facts.append("one of " + ", ".join(v["name"] for v in self.enums[reg["enum"]]["values"]))
        if prop.get("setter", "").startswith("set"):  # others are the scene loader's (Label::pointAtText)
            facts.append(f"in code `{prop['name']}()` and `{self.setter_signature(t, prop['setter'])}`")
        return bullet(head, facts, prop)

    def type_page(self, name):
        t, reg = self.types[name], self.registry.get(name, {})
        reg_props = {p["name"]: p for p in reg.get("properties", [])}
        reg_signals = {s["name"]: s for s in reg.get("signals", [])}
        chain = self.chain(name)
        lines = [f"# {name}" + (f" : {' : '.join(chain)}" if chain else ""), "", paragraphs(t), "",
                 f'`#include "{t.get("file", "")}"`' + ("" if reg.get("constructible", True) else
                                                        ". A base type: scenes place only its descendants."), ""]
        props, signals, methods, structs = self.members(name)
        if props:
            lines += ["## Properties", "", *[self.property_bullet(t, p, reg_props.get(p["name"], {})) for p in props], ""]
        if signals:
            lines += ["## Signals", "", *[bullet(s["name"] + reg_signals.get(s["name"], {}).get("args", "()"), [], s)
                                          for s in signals], ""]
        if methods:
            lines += ["## Methods", "", *[bullet(m.get("signature") or m["name"],
                                                 ["a signal can call it"] if m["kind"] == "method" else [], m)
                                          for m in methods], ""]
        if structs:
            lines += ["## Structs", "", *[bullet(s.get("signature") or s.get("qualified") or s["name"], [], s)
                                          for s in structs], ""]
        inherited = []
        for base in chain:
            names = [m["name"] for group in self.members(base)[:3] for m in group]
            if names:
                inherited.append(f"- {base} ({slug(base)}.md): " + ", ".join(dict.fromkeys(names)))
        if inherited:
            lines += ["## Inherited", "", *inherited, ""]
        return "\n".join(lines)

    def function_page(self, name):
        p = self.pages[name]
        lines = [f"# {name}", "", paragraphs(p), "", f'`#include "{p.get("file", "")}"`', ""]
        lines += [bullet(e.get("signature") or e["qualified"], [], e) for e in p.get("entries", [])]
        return "\n".join(lines) + "\n"

    def enums_page(self):
        lines = ["# Enums", ""]
        for name in sorted(self.enums):
            lines += [f"## {name}", "", paragraphs(self.enums[name]), "",
                      *[bullet(v["name"], [], v) for v in self.enums[name]["values"]], ""]
        return "\n".join(lines)

    def index_page(self):
        lines = ["# duality reference", "",
                 "One short file per node type, generated from the engine's headers. Each lists the type's own "
                 "members and names the inherited ones.", ""]
        entries = [(title, sorted(n for n in self.types if self.group(n) == title), self.types) for title, _ in GROUPS]
        entries.append(("Functions and values", sorted(self.pages, key=str.lower), self.pages))
        for title, names, source in entries:
            if names:
                lines += [f"## {title}", "",
                          *[f"- {slug(n)}.md: {n}. " + source[n].get("summary", "").replace("\n", " ") for n in names], ""]
        lines += ["- enums.md: every enum's values, with what each does.", ""]
        return "\n".join(lines)


def run_tests():
    import unittest

    docs = {
        "types": [
            {"name": "Node", "summary": "The base.", "details": "", "file": "duality/a/node.h", "members": [],
             "code": [{"name": "ready", "qualified": "Node::ready", "kind": "function",
                       "signature": "virtual void ready()", "summary": "Runs once.", "details": ""}]},
            {"name": "Lamp", "summary": "A light.", "details": "More.", "file": "duality/a/lamp.h", "code": [],
             "members": [{"name": "power", "kind": "property", "summary": "How bright.", "details": "In steps.",
                          "hints": {"range": [0.0, 4.0]}},
                         {"name": "mode", "kind": "property", "summary": "Where.", "details": ""},
                         {"name": "blown", "kind": "signal", "summary": "It broke.", "details": ""},
                         {"name": "blink", "kind": "method", "signature": "void blink()", "summary": "Blinks.",
                          "details": "As in:\n\n    lamp->blink();"}]},
        ],
        "enums": [{"name": "Mode", "summary": "Modes.", "details": "",
                   "values": [{"name": "On", "summary": "Lit.", "details": ""},
                              {"name": "Off", "summary": "Dark.", "details": ""}]}],
        "pages": [{"name": "Save data", "summary": "Saving.", "details": "", "file": "duality/save/save.h",
                   "entries": [{"name": "load", "qualified": "save::load", "signature": "bool load()",
                                "summary": "Loads.", "details": ""}]}],
    }
    registry = {"types": [
        {"name": "Node", "base": None, "properties": [], "signals": []},
        {"name": "Lamp", "base": "Node", "signals": [{"name": "blown", "args": "(Lamp&)"}],
         "properties": [{"name": "power", "type": "int", "default": 2},
                        {"name": "mode", "type": "enum", "enum": "Mode", "default": "On"}]}]}

    class Tests(unittest.TestCase):
        def setUp(self):
            self.files = PlainSite(docs, registry, icons=set()).files()

        def test_each_member_is_one_bullet(self):
            page = self.files["lamp.md"]
            self.assertTrue(page.startswith("# Lamp : Node\n\nA light.\n\nMore.\n"))
            self.assertIn("- `int power = 2` (0 to 4): How bright. In steps.\n", page)
            self.assertIn("- `Mode mode = On` (one of On, Off): Where.\n", page)
            self.assertIn("- `blown(Lamp&)`: It broke.\n", page)
            self.assertIn("- `void blink()` (a signal can call it): Blinks.\n\n  As in:\n\n      lamp->blink();\n", page)
            self.assertIn("- Node (node.md): ready\n", page)

        def test_other_pages(self):
            self.assertEqual(sorted(self.files), ["enums.md", "index.md", "lamp.md", "node.md", "save-data.md"])
            self.assertIn("- lamp.md: Lamp. A light.\n", self.files["index.md"])
            self.assertIn("- `bool load()`: Loads.\n", self.files["save-data.md"])
            self.assertIn("- `Off`: Dark.\n", self.files["enums.md"])

    result = unittest.TextTestRunner(verbosity=1).run(unittest.defaultTestLoader.loadTestsFromTestCase(Tests))
    return 0 if result.wasSuccessful() else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--docs", type=Path)
    ap.add_argument("--registry", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--test", action="store_true", help="run the generator's own tests")
    args = ap.parse_args()
    if args.test:
        return run_tests()
    if not (args.docs and args.registry and args.out):
        ap.error("--docs, --registry and --out are required")
    site = PlainSite(json.loads(args.docs.read_text(encoding="utf-8")),
                     json.loads(args.registry.read_text(encoding="utf-8")))
    files = site.files()
    write_pages(files, args.out)
    print(f"plain_reference: {len(files)} files, {sum(map(len, files.values())) // 1024} KB in {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
