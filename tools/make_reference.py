"""make_reference: the engine's class reference for the docs site, as Markdown pages.

    python tools/make_reference.py --docs build/site/docs.json --registry REGISTRY.json --out site/reference
    python tools/make_reference.py --test

Two inputs, the same pair the editor's Docs panel merges (editor/project/node_types/type_catalog.h):
- docs.json (tools/dldoc, engine only): every type's, member's, enum's and page's text.
- registry.json (dlscene, from any game's build): base classes, property types and
  defaults, signal and method arguments. A game's registry also holds its own types; only
  the types docs.json documents are used.

The model is Godot's doc/tools/make_rst.py: one page per type (inheritance, description,
member tables, then each member in detail), one per `@page` (free functions), one for the
enums, and an index grouped like the add-node dialog. The pages are generated, never
edited: a fix goes in the `///` comment. Files are rewritten only when their text changes,
so the live preview (site/make.py serve) doesn't loop. docs/docs-site-plan.md, piece S-2.
"""

import argparse
import json
import re
import sys
from pathlib import Path

# The index's groups, by the folder a type is declared in (duality/nodes/<folder>/).
GROUPS = [
    ("Core", ("object", "tree", "io")),
    ("2D", ("2d",)),
    ("3D", ("3d",)),
    ("GUI", ("gui",)),
    ("Audio", ("audio",)),
]

# The node icons (editor/icons/nodes/TYPE.png; the build copies them to _static/icons/nodes/) and the
# family each is drawn in (docs/editor-identity.html, section 3). A type without an icon uses its
# nearest base's, as the editor does, and so shows that base's family. A test checks that every
# icon file is listed here.
REPO = Path(__file__).resolve().parent.parent
ICON_DIR = REPO / "editor" / "icons" / "nodes"
FAMILIES = {  # family -> (its name on the badge, icons drawn in it)
    "2d": ("2D", {"AnimatedSprite2D", "Background2D", "Camera2D", "Marker2D", "Node2D", "Parallax2D",
                  "Sprite2D", "TileMapLayer", "VisibleOnScreenNotifier2D"}),
    "3d": ("3D", {"Camera3D", "DirectionalLight3D", "MeshInstance3D", "Node3D", "RearPlane3D", "ShadowVolume3D",
                  "Sky3D", "Sprite3D", "AnimatedSprite3D", "SubViewport"}),
    "physics": ("Physics", {"Area2D", "CharacterBody2D", "CollisionObject2D", "PhysicsBody2D", "RayCast2D",
                            "ShapeCast2D", "StaticBody2D"}),
    "gui": ("GUI", {"Button", "CanvasLayer", "Control", "Keyboard", "Label"}),
    "audio": ("Audio", {"AudioStreamPlayer", "AudioStreamPlayer2D", "AudioStreamPlayer3D"}),
    "plain": ("Node", {"Node", "Instance"}),
}


def slug(name):
    """A file or label name: 'Save data' -> 'save-data'."""
    return re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")


def label(page, member=None):
    """A Sphinx reference target, unique across the site."""
    return "ref-" + slug(page) + ("-" + slug(member) if member else "")


def unique_labels(page, names):
    """One target per entry; overloads (operators, constructors) get -2, -3, ... after
    the first, which is the one text links reach."""
    seen, out = {}, []
    for n in names:
        base = label(page, n)
        seen[base] = seen.get(base, 0) + 1
        out.append(base if seen[base] == 1 else f"{base}-{seen[base]}")
    return out


def name_text(name):
    """A member's name as shown in tables and headings; operators as code."""
    return name if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_:]*", name) else code_span(name)


def cell(text):
    """Text safe inside a Markdown table cell."""
    return text.replace("|", "\\|").replace("\n", " ")


def code_span(text):
    """Inline code that may itself hold backticks."""
    fence = "``" if "`" in text else "`"
    pad = " " if fence == "``" else ""
    return f"{fence}{pad}{text}{pad}{fence}"


def md_escape(text):
    """Text that Markdown shows as written (CommonMark lets any ASCII punctuation be escaped)."""
    return re.sub(r"([\\`*_{}\[\]<>()#+\-.!|&~^=:;,\"'%$@?/])", r"\\\1", text)


# Words a signature colours as types though they have no page (C++'s and the engine's value
# types), and C++ keywords it marks.
VALUE_TYPES = {"void", "bool", "char", "int", "unsigned", "float", "double", "size_t", "int8_t", "int16_t",
               "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t", "fx12", "angle",
               "Vector2", "Vector3", "Vector2i", "Rect2", "Color", "EulerAngles", "String", "NodePath",
               "Signal", "Texture", "Font", "Material", "Mesh", "Sound", "SoundEntry", "TileMap",
               "PointList", "Engine", "Screen"}
KEYWORDS = {"const", "constexpr", "virtual", "static", "inline", "struct", "class", "enum", "override",
            "nullptr", "true", "false", "operator", "explicit", "noexcept"}


def number(v, places=3):
    """A default as a person writes it: 0.5000 -> 0.5. Fixed point stores most decimals
    inexactly, so a few places are shown; an angle is kept in units of about 0.01 degree,
    so one place (75.003662109375 -> 75)."""
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, float):
        text = f"{v:.{places}f}".rstrip("0").rstrip(".")
        return "0" if text == "-0" else text
    return str(v)


def default_text(prop):
    v = prop.get("default")
    if v is None:
        return ""
    places = 1 if prop.get("type") in ("angle", "EulerAngles") else 3
    if isinstance(v, list):
        return "(" + ", ".join(number(x, places) for x in v) + ")"
    if isinstance(v, str):
        return v if prop.get("type") in ("enum", "Color") else json.dumps(v)
    return number(v, places)


class Site:
    """docs.json and registry.json merged, with what every page needs to link."""

    def __init__(self, docs, registry, icons=None):
        self.icons = icons if icons is not None else {p.stem for p in ICON_DIR.glob("*.png")}
        self.headers = {}  # path -> text, for setter_signature
        self.types = {t["name"]: t for t in docs["types"]}
        self.enums = {e["name"]: e for e in docs["enums"]}
        self.pages = {p["name"]: p for p in docs["pages"]}
        self.registry = {t["name"]: t for t in registry["types"]} if registry else {}
        self.registry_enums = {e["name"]: e for e in registry.get("enums", [])} if registry else {}
        self.warnings = [f"{n} is not in the registry (rebuild the game it came from)"
                         for n in self.types if registry and n not in self.registry]

    def base(self, name):
        b = self.registry.get(name, {}).get("base")
        return b if b in self.types else None

    def chain(self, name):
        """The type's bases, nearest first."""
        out = []
        b = self.base(name)
        while b:
            out.append(b)
            b = self.base(b)
        return out

    def children(self, name):
        return sorted(n for n in self.types if self.base(n) == name)

    def group(self, name):
        path = self.types[name].get("file", "")
        m = re.search(r"nodes/([^/]+)/", path)
        folder = m.group(1) if m else ""
        for title, folders in GROUPS:
            if folder in folders:
                return title
        return "Core"

    def icon(self, name):
        """The icon the editor shows for the type: its own, or its nearest base's; None if neither."""
        return next((n for n in [name, *self.chain(name)] if n in self.icons), None)

    def family(self, name):
        """The family key ("2d", "3d" ...) of the type's icon."""
        icon = self.icon(name)
        return next((key for key, (_, icons) in FAMILIES.items() if icon in icons), "plain")

    def icon_md(self, name):
        """The type's icon as an inline image, for a page in site/reference/ (Sphinx copies the file
        from editor/icons/nodes/ into the built site)."""
        icon = self.icon(name)
        return f"![](../../editor/icons/nodes/{icon}.png){{.dl-icon}}" if icon else ""

    # Signatures ------------------------------------------------------------------------

    def signature(self, sig, name):
        """A C++ declaration as one line of Markdown, Godot's way: types coloured (and linked when
        they have a page), keywords marked, the declared name in bold, the rest as written.
        The page styles the line (class dl-sig) in the code font."""
        out, named = [], False
        for tok in re.findall(r"[A-Za-z_][A-Za-z0-9_]*|\d[\w.]*|\s+|.", sig):
            if tok == name and not named:
                out.append(f"**{md_escape(tok)}**")
                named = True
            elif tok in self.types or tok in self.enums:
                out.append(self.type_link(tok))  # a link; the page colours links in signatures as types
            elif tok in VALUE_TYPES:
                out.append(f"[{md_escape(tok)}]{{.dl-type}}")
            elif tok in KEYWORDS:
                out.append(f"[{tok}]{{.dl-kw}}")
            elif tok[0].isdigit():
                out.append(f"[{md_escape(tok)}]{{.dl-num}}")
            else:
                out.append(md_escape(tok))
        return "".join(out)

    def setter_signature(self, t, setter):
        """A property's setter as declared in the type's header (docs.json names the setter but
        doesn't hold its declaration); `void setX(...)` when the header can't be read."""
        path = REPO / t.get("file", "")
        if path not in self.headers:
            self.headers[path] = path.read_text(encoding="utf-8") if path.is_file() else ""
        m = re.search(rf"\bvoid\s+{re.escape(setter)}\s*\([^)]*\)", self.headers[path])
        return re.sub(r"\s+", " ", m.group(0)) if m else f"void {setter}(...)"

    def property_line(self, prop, reg):
        """A property as Godot heads it: type, name, default."""
        kind = reg.get("enum") if reg.get("type") == "enum" else reg.get("type")
        if not kind:
            return self.signature(prop.get("signature", ""), prop["name"])
        text = f"{self.signature(kind, None)} **{md_escape(prop['name'])}**"
        default = default_text(reg)
        return text + (f" = {code_span(default)}" if default else "")

    # Links ----------------------------------------------------------------------------

    def type_link(self, name):
        if name in self.types:
            return f"[{name}]({slug(name)}.md)"
        if name in self.enums:
            return f"[{name}](enums.md#{label('enums', name)})"
        return name

    @staticmethod
    def in_struct(type_name, entry):
        """Whether a code entry is a struct declared in the type, or one of its members
        (KinematicCollision2D::collider), rather than a member of the type itself."""
        if entry["kind"] in ("class", "variable"):
            return True
        qualified = entry.get("qualified") or ""
        return "::" in qualified and qualified.rsplit("::", 1)[0] != type_name

    def link_code(self, page, text):
        """`name` in a doc's text becomes a link when it names a type, an enum, or a member
        of this page or of its bases; anything else stays as written."""
        members = {}
        for owner in [page] + self.chain(page) if page in self.types else [page]:
            for m in self.types.get(owner, {}).get("members", []) + self.types.get(owner, {}).get("code", []):
                if not self.in_struct(owner, m):  # `position` means the type's, not a struct field's
                    members.setdefault(m["name"], owner)

        def replace(match):
            word = match.group(1)
            bare = word[:-2] if word.endswith("()") else word
            if bare in self.types:
                return f"[`{word}`]({slug(bare)}.md)"
            if bare in self.enums:
                return f"[`{word}`](enums.md#{label('enums', bare)})"
            if bare in members:
                owner = members[bare]
                target = "" if owner == page else f"{slug(owner)}.md"
                return f"[`{word}`]({target}#{label(owner, bare)})"
            return match.group(0)

        out = []
        for line in text.split("\n"):
            # Lines indented four spaces are examples: code, never linked.
            out.append(line if line.startswith("    ") else re.sub(r"`([A-Za-z_][A-Za-z0-9_]*(?:\(\))?)`", replace, line))
        return "\n".join(out)

    def doc_text(self, page, entry):
        """Summary and details as Markdown paragraphs (details keep their examples)."""
        parts = [entry.get("summary", ""), entry.get("details", "")]
        return "\n\n".join(self.link_code(page, p) for p in parts if p)

    def first_sentence(self, page, entry):
        return cell(self.link_code(page, entry.get("summary", "")))

    # Pages ----------------------------------------------------------------------------

    def type_page(self, name):
        t = self.types[name]
        reg = self.registry.get(name, {})
        reg_props = {p["name"]: p for p in reg.get("properties", [])}
        reg_signals = {s["name"]: s for s in reg.get("signals", [])}
        # Godot's head: title (with the editor's icon), family and inheritance, one-line summary,
        # then the longer description under its own heading.
        icon = self.icon_md(name)
        lines = [f"({label(name)})=", f"# {icon} {name}" if icon else f"# {name}", ""]
        fam = self.family(name)
        head = f"[{FAMILIES[fam][0]}]{{.dl-family .dl-family-{fam}}}"
        chain = self.chain(name)
        if chain:
            head += " **Inherits:** " + " < ".join(self.type_link(b) for b in chain)
        lines += ["{.dl-type-line}", head, ""]
        kids = self.children(name)
        if kids:
            lines += ["**Inherited by:** " + ", ".join(self.type_link(k) for k in kids), ""]
        if t.get("summary"):
            lines += [self.link_code(name, t["summary"]), ""]
        if reg and not reg.get("constructible", True):
            lines += ["A base type: it isn't placed in a scene itself, only its descendants are.", ""]
        if t.get("details"):
            lines += ["## Description", "", self.link_code(name, t["details"]), ""]

        # Godot's sections: every function a script calls or overrides is a method, registered
        # (DL_METHOD: a scene file can connect a signal to it) or not; virtual ones say so in
        # their signature. Structs the methods take or return, with their fields, come last.
        members = t.get("members", [])
        props = [m for m in members if m["kind"] == "property"]
        signals = [m for m in members if m["kind"] == "signal"]
        code = t.get("code", [])
        methods = [m for m in members if m["kind"] == "method"] + \
                  [c for c in code if not self.in_struct(name, c)]
        structs = [c for c in code if self.in_struct(name, c)]
        everything = props + signals + methods + structs
        targets = dict(zip(map(id, everything), unique_labels(name, [e["name"] for e in everything])))

        # The tables: one line per member, linking to its detail below.
        if props:
            lines += ["## Properties", "", "| Type | Name | Default |", "|---|---|---|"]
            for p in props:
                r = reg_props.get(p["name"], {})
                kind = r.get("enum") if r.get("type") == "enum" else r.get("type", "")
                lines.append(f"| {self.type_link(kind) if kind else ''} | "
                             f"[{name_text(p['name'])}](#{targets[id(p)]}) | {cell(code_span(default_text(r)) if default_text(r) else '')} |")
            lines.append("")
        for title, entries in (("Signals", signals), ("Methods", methods), ("Structs", structs)):
            if not entries:
                continue
            lines += [f"## {title}", "", "| Name | Description |", "|---|---|"]
            for e in entries:
                shown = e.get("qualified") if e["kind"] == "variable" else e["name"]
                lines.append(f"| [{name_text(shown or e['name'])}](#{targets[id(e)]}) | {self.first_sentence(name, e)} |")
            lines.append("")

        # The details, under Godot's section names.
        for title, entries in (("Property descriptions", props), ("Signal descriptions", signals),
                               ("Method descriptions", methods), ("Struct descriptions", structs)):
            if not entries:
                continue
            lines += [f"## {title}", ""]
            # Each entry as Godot's: a signature line (the link target), the accessors of a
            # property that has them, the facts the editor enforces, then the text.
            for e in entries:
                r = reg_props.get(e["name"], {})
                if e["kind"] == "property":
                    head = self.property_line(e, r)
                else:
                    sig = e.get("signature", "")
                    if not sig and e["kind"] == "signal":
                        sig = e["name"] + reg_signals.get(e["name"], {}).get("args", "")
                    head = self.signature(sig, e["name"]) if sig else f"**{md_escape(e['name'])}**"
                lines += [f"({targets[id(e)]})=", "{.dl-sig}", head, ""]
                if e.get("setter", "").startswith("set"):  # others are the scene loader's (Label::pointAtText)
                    setter = self.setter_signature(t, e["setter"])
                    lines += ["{.dl-accessors}",
                              f"- {self.signature(setter, e['setter'])}",
                              f"- {self.signature(e.get('signature', ''), e['name'])}", ""]
                facts = []
                rng = (e.get("hints") or {}).get("range")
                if rng:
                    facts.append(f"Range {number(rng[0])} to {number(rng[1])}"
                                 + (f", in steps of {number(rng[2])}." if len(rng) > 2 else "."))
                if r.get("type") == "enum":
                    facts.append(f"Values: {self.type_link(r['enum'])}.")
                if e["kind"] == "method":
                    facts.append("A scene file can connect a signal to it.")
                if facts:
                    lines += ["{.dl-facts}", " ".join(facts), ""]
                lines += [self.doc_text(name, e), ""]

        lines += ["---", "", f"Declared in {code_span(t.get('file', ''))}, line {t.get('line', '?')}.", ""]
        return "\n".join(lines)

    def function_page(self, name):
        p = self.pages[name]
        lines = [f"({label(name)})=", f"# {name}", "", self.doc_text(name, p), ""]
        entries = p.get("entries", [])
        targets = unique_labels(name, [e["qualified"] for e in entries])
        if entries:
            lines += ["## Contents", "", "| Name | Description |", "|---|---|"]
            for e, target in zip(entries, targets):
                lines.append(f"| [{name_text(e['qualified'])}](#{target}) | {self.first_sentence(name, e)} |")
            lines += ["", "## Descriptions", ""]
            for e, target in zip(entries, targets):
                sig = e.get("signature")
                head = self.signature(sig, e["name"]) if sig else f"**{md_escape(e['qualified'])}**"
                lines += [f"({target})=", "{.dl-sig}", head, "", self.doc_text(name, e), ""]
        lines += ["---", "", f"Declared in {code_span(p.get('file', ''))}.", ""]
        return "\n".join(lines)

    def enums_page(self):
        lines = ["(ref-enums)=", "# Enums", "",
                 "The value lists that properties take. In a scene file and in code a value is written by its name.", ""]
        for name in sorted(self.enums):
            e = self.enums[name]
            numbers = {v["name"]: v["value"] for v in self.registry_enums.get(name, {}).get("values", [])}
            lines += [f"({label('enums', name)})=", f"## {name}", "", self.doc_text(name, e), "",
                      "| Value | Meaning |", "|---|---|"]
            for v in e["values"]:
                n = f" ({numbers[v['name']]})" if v["name"] in numbers else ""
                text = " ".join(x for x in (v.get("summary", ""), v.get("details", "")) if x)
                lines.append(f"| {code_span(v['name'])}{n} | {cell(self.link_code(name, text))} |")
            lines.append("")
        return "\n".join(lines)

    def index_page(self):
        lines = ["# Reference", "",
                 "Every node type, function and enum of the engine, generated from the comments in its "
                 "headers: the same text the editor's Docs panel and tooltips show.", ""]
        # Each group: a hidden toctree for the sidebar, and a table the page shows (icon, name, summary).
        for title, _ in GROUPS:
            names = sorted(n for n in self.types if self.group(n) == title)
            if names:
                lines += ["```{toctree}", f":caption: {title}", ":hidden:", "",
                          *[slug(n) for n in names], "```", "",
                          f"## {title}", "", '<div class="dl-type-index">', "",
                          "| | Type | Description |", "|---|---|---|"]
                lines += [f"| {self.icon_md(n)} | [{n}]({slug(n)}.md) | "
                          f"{cell(self.first_sentence(n, self.types[n]).replace('](#', f']({slug(n)}.md#'))} |" for n in names]
                lines += ["", "</div>", ""]
        page_names = sorted(self.pages, key=str.lower)
        lines += ["```{toctree}", ":caption: Functions and values", ":hidden:", "",
                  *[slug(n) for n in page_names], "enums", "```", "",
                  "## Functions and values", "", "| Page | Description |", "|---|---|"]
        lines += [f"| [{n}]({slug(n)}.md) | {cell(self.first_sentence(n, self.pages[n]).replace('](#', f']({slug(n)}.md#'))} |" for n in page_names]
        lines += ["| [Enums](enums.md) | Every enum's values, with what each does. |", ""]
        return "\n".join(lines)

    def files(self):
        """Every page: file name -> text."""
        out = {"index.md": self.index_page(), "enums.md": self.enums_page()}
        for n in self.types:
            out[slug(n) + ".md"] = self.type_page(n)
        for n in self.pages:
            out[slug(n) + ".md"] = self.function_page(n)
        return out


def write_pages(files, out_dir):
    """Writes only what changed and removes pages of types that no longer exist."""
    out_dir.mkdir(parents=True, exist_ok=True)
    changed = 0
    for name, text in files.items():
        path = out_dir / name
        if not path.exists() or path.read_text(encoding="utf-8") != text:
            path.write_text(text, encoding="utf-8", newline="\n")
            changed += 1
    for path in out_dir.glob("*.md"):
        if path.name not in files:
            path.unlink()
            changed += 1
    return changed


# Tests ------------------------------------------------------------------------------------

def run_tests():
    import unittest

    docs = {
        "types": [
            {"name": "Node", "summary": "The base.", "details": "", "file": "duality/nodes/object/node.h", "line": 1,
             "members": [], "code": [{"name": "ready", "qualified": "Node::ready", "kind": "function",
                                      "signature": "virtual void ready()", "summary": "Runs once.", "details": "",
                                      "virtual": True}]},
            {"name": "Sprite2D", "summary": "An image.", "details": "See `frame` and `Node`; `nothing` stays.\n\n    `frame` in code",
             "file": "duality/nodes/2d/canvas/sprite2d.h", "line": 9,
             "members": [
                 {"name": "frame", "kind": "property", "summary": "Which frame.", "details": "",
                  "signature": "int frame = 0", "hints": {"range": [0.0, 4.0, 0.5]}},
                 {"name": "screens", "kind": "property", "summary": "Where.", "details": "",
                  "signature": "Screens screens() const", "setter": "setScreens"},
                 {"name": "finished", "kind": "signal", "summary": "Done | then `ready()` again.", "details": "",
                  "signature": ""}]},
        ],
        "enums": [{"name": "Screens", "summary": "Screens.", "details": "",
                   "values": [{"name": "Top", "summary": "The top one.", "details": ""}]}],
        "pages": [{"name": "Save data", "summary": "Saving.", "details": "", "file": "duality/save/save.h",
                   "entries": [{"name": "load", "qualified": "save::load", "kind": "function",
                                "signature": "bool load()", "summary": "Loads.", "details": ""}]}],
    }
    registry = {
        "types": [
            {"name": "Node", "base": None, "constructible": True, "properties": [], "signals": [], "methods": []},
            {"name": "Sprite2D", "base": "Node", "constructible": True,
             "properties": [{"name": "frame", "type": "int", "default": 0},
                            {"name": "screens", "type": "enum", "enum": "Screens", "default": "Top"}],
             "signals": [{"name": "finished", "args": "(Sprite2D&)"}], "methods": []},
            {"name": "Game", "base": "Sprite2D", "constructible": True, "properties": [], "signals": [], "methods": []},
        ],
        "enums": [{"name": "Screens", "values": [{"name": "Top", "value": 0}]}],
    }

    class Tests(unittest.TestCase):
        def setUp(self):
            self.site = Site(docs, registry, icons={"Node", "Sprite2D"})
            self.files = self.site.files()

        def test_one_page_each(self):
            self.assertEqual(sorted(self.files), ["enums.md", "index.md", "node.md", "save-data.md", "sprite2d.md"])

        def test_game_types_are_left_out(self):
            self.assertNotIn("Game", self.files["sprite2d.md"])

        def test_inheritance_both_ways(self):
            self.assertIn("**Inherits:** [Node](node.md)", self.files["sprite2d.md"])
            self.assertIn("**Inherited by:** [Sprite2D](sprite2d.md)", self.files["node.md"])

        def test_property_table(self):
            page = self.files["sprite2d.md"]
            self.assertIn("| int | [frame](#ref-sprite2d-frame) | `0` |", page)
            self.assertIn("| [Screens](enums.md#ref-enums-screens) | [screens](#ref-sprite2d-screens) | `Top` |", page)

        def test_pipes_escaped_in_tables(self):
            self.assertIn("| Done \\| then [", self.files["sprite2d.md"])

        def test_links_in_text(self):
            page = self.files["sprite2d.md"]
            self.assertIn("See [`frame`](#ref-sprite2d-frame) and [`Node`](node.md); `nothing` stays.", page)
            self.assertIn("then [`ready()`](node.md#ref-node-ready) again", page)  # a base's member
            self.assertIn("    `frame` in code", page)  # examples aren't linked

        def test_details(self):
            page = self.files["sprite2d.md"]
            # Godot's entry: the signature line is the target; a property's accessors follow it.
            self.assertIn("(ref-sprite2d-frame)=\n{.dl-sig}\n[int]{.dl-type} **frame** = `0`\n", page)
            self.assertIn("(ref-sprite2d-screens)=\n{.dl-sig}\n[Screens](enums.md#ref-enums-screens) **screens** = `Top`\n", page)
            self.assertIn("{.dl-accessors}\n- [void]{.dl-type} **setScreens**\\([Screens](enums.md#ref-enums-screens) screens\\)\n"
                          "- [Screens](enums.md#ref-enums-screens) **screens**\\(\\) [const]{.dl-kw}\n", page)
            self.assertIn("{.dl-facts}\nValues: [Screens](enums.md#ref-enums-screens).", page)
            self.assertIn("Range 0 to 4, in steps of 0.5.", page)
            self.assertIn("{.dl-sig}\n**finished**\\([Sprite2D](sprite2d.md)\\&\\)\n", page)
            self.assertIn("Declared in `duality/nodes/2d/canvas/sprite2d.h`, line 9.", page)

        def test_signature(self):
            sig = self.site.signature("virtual void line(Engine engine, int y, LayerLine &line) const", "line")
            self.assertEqual(sig, "[virtual]{.dl-kw} [void]{.dl-type} **line**\\([Engine]{.dl-type} engine\\, "
                                  "[int]{.dl-type} y\\, LayerLine \\&line\\) [const]{.dl-kw}")
            self.assertEqual(self.site.signature("int opacity = 16", "opacity"),
                             "[int]{.dl-type} **opacity** \\= [16]{.dl-num}")
            self.assertEqual(md_escape("a*b_<c>"), "a\\*b\\_\\<c\\>")

        def test_overloads_get_their_own_targets(self):
            self.assertEqual(unique_labels("Vector2", ["operator+", "operator-", "length"]),
                             ["ref-vector2-operator", "ref-vector2-operator-2", "ref-vector2-length"])
            self.assertEqual(name_text("operator[]"), "`operator[]`")
            self.assertEqual(name_text("save::load"), "save::load")

        def test_methods_and_structs(self):
            # A virtual function is a method like any other, marked by its signature.
            page = self.files["node.md"]
            self.assertIn("## Methods\n\n| Name | Description |\n|---|---|\n| [ready](#ref-node-ready) | Runs once. |", page)
            self.assertIn("[virtual]{.dl-kw} [void]{.dl-type} **ready**", page)
            self.assertNotIn("## Overrides", page)
            # A struct and its members go to Structs, whatever their kind.
            self.assertTrue(Site.in_struct("Body", {"kind": "class", "name": "Hit"}))
            self.assertTrue(Site.in_struct("Body", {"kind": "variable", "name": "x", "qualified": "Hit::x"}))
            self.assertTrue(Site.in_struct("Body", {"kind": "function", "name": "operator bool",
                                                    "qualified": "Hit::operator bool"}))
            self.assertFalse(Site.in_struct("Body", {"kind": "function", "name": "move", "qualified": "Body::move"}))
            self.assertFalse(Site.in_struct("Body", {"kind": "method", "name": "play"}))

        def test_function_page(self):
            page = self.files["save-data.md"]
            self.assertIn("[save::load](#ref-save-data-save-load)", page)
            self.assertIn("(ref-save-data-save-load)=\n{.dl-sig}\n[bool]{.dl-type} **load**\\(\\)\n", page)

        def test_enum_numbers(self):
            self.assertIn("| `Top` (0) | The top one. |", self.files["enums.md"])

        def test_index_groups(self):
            index = self.files["index.md"]
            self.assertIn(":caption: Core", index)
            self.assertIn(":caption: 2D", index)
            self.assertLess(index.index("node\n"), index.index("sprite2d\n"))
            self.assertIn("| [Sprite2D](sprite2d.md) | An image. |", index)
            self.assertIn("| [Save data](save-data.md) | Saving. |", index)

        def test_icons_and_families(self):
            self.assertIn("# ![](../../editor/icons/nodes/Sprite2D.png){.dl-icon} Sprite2D", self.files["sprite2d.md"])
            self.assertIn("[2D]{.dl-family .dl-family-2d} **Inherits:**", self.files["sprite2d.md"])
            self.assertIn("[Node]{.dl-family .dl-family-plain}\n", self.files["node.md"])
            # Without its own icon a type shows its base's, and the base's family.
            site = Site(docs, registry, icons={"Node"})
            self.assertEqual(site.icon("Sprite2D"), "Node")
            self.assertEqual(site.family("Sprite2D"), "plain")
            self.assertEqual(Site(docs, registry, icons=set()).icon_md("Sprite2D"), "")

        def test_every_icon_has_a_family(self):
            listed = set().union(*(icons for _, icons in FAMILIES.values()))
            self.assertEqual({p.stem for p in ICON_DIR.glob("*.png")} - listed, set())

        def test_defaults(self):
            self.assertEqual(default_text({"type": "angle", "default": 75.003662109375}), "75")
            self.assertEqual(number(0.125), "0.125")
            self.assertEqual(default_text({"type": "Vector2", "default": [0.0, 1.5]}), "(0, 1.5)")
            self.assertEqual(default_text({"type": "String", "default": ""}), '""')
            self.assertEqual(default_text({"type": "Color", "default": "#2142a5"}), "#2142a5")

        def test_only_changes_written(self):
            import tempfile
            with tempfile.TemporaryDirectory() as d:
                out = Path(d)
                (out / "gone.md").write_text("old")
                self.assertEqual(write_pages(self.files, out), len(self.files) + 1)
                self.assertEqual(write_pages(self.files, out), 0)
                self.assertFalse((out / "gone.md").exists())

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
    if not (args.docs and args.out):
        ap.error("--docs and --out are required")
    docs = json.loads(args.docs.read_text(encoding="utf-8"))
    registry = json.loads(args.registry.read_text(encoding="utf-8")) if args.registry else None
    site = Site(docs, registry)
    for w in site.warnings:
        print(f"make_reference: warning: {w}", file=sys.stderr)
    changed = write_pages(site.files(), args.out)
    print(f"make_reference: {len(site.types)} types, {len(site.pages)} pages, {len(site.enums)} enums; {changed} files changed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
