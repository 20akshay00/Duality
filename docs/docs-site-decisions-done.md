# Docs site: decisions of finished pieces that chapters do not need

Moved out of docs-site-plan.md on 2026-12-05: the site scaffold, the reference generator and the
theme. Read only when working on those (S-3, S-5, H-1, a reference or theme change).

Made in S-1 / S-2 (2026-12-03):
- The site's source is `site/` at the repo root; output in `build/site/`.
- Windows Python (3.14, through the `py` launcher) with a venv in `site/.venv`, not MSYS2's: the
  site needs nothing from MSYS2 except dldoc's DLLs.
- The class pages merge docs.json (text) with a game's registry.json (bases, property types,
  defaults, signal arguments), as the editor's Docs panel does; game types are dropped because
  only types in the engine-only docs.json get pages. No change to dldoc was needed.
- Godot's page layout: Inherits / Inherited by, description, tables (Properties: type, name,
  default; Signals, Methods, Overrides, Code: name, summary), then each member in detail with its
  signature, setter, range and enum. Enums share one page; `@page` headers are "Functions and
  values". Index grouped by the folder under `duality/nodes/` (Core, 2D, 3D, GUI, Audio).
- `` `name` `` in a doc becomes a link when it names a type, an enum, or a member of the page or
  its bases; examples (indented four spaces) are never linked. Overloads get `-2`, `-3` targets;
  text links reach the first.
- Defaults: three decimals at most (fixed point stores most decimals inexactly), angles one
  (75.0037 shows as 75).

Made in S-4 (2026-12-03):
- Pink (the top screen) marks where you are: Furo's brand colour, the sidebar's current page.
  Cyan (the bottom screen) marks links. On light pages both are darkened until text in them
  reaches 4.5:1 (`#be2a6f`, `#087a8c`); dark pages use the editor's own (`#ff74b0`, `#57d4e5`).
  Surfaces and inks are the editor's (docs/editor-identity.html).
- IBM Plex Sans and Mono, the editor's type, chosen by the owner from a trial of seven (system,
  Plex, Plex with Silkscreen titles, Atkinson Hyperlegible, Inter, Space Grotesk, Geist). The web
  fonts are IBM's own (`third_party/ibm-plex/web/`, from the releases already vendored), copied
  into the built site with OFL.txt; headings in semibold.
- Code colours from the palette (`site/_ext/duality_pygments.py`): keywords pink, types cyan,
  strings green, numbers coral, preprocessor lavender, constants yellow, comments muted; each
  4.5:1 or more on the code background (light `#f3f1f6`, dark `#1b1a20`).
- The sidebar's brand is one pixel-art image, logo and wordmark side by side (`make_banner.py
  --lockup light|dark`: the README banner's glyphs, so the Silkscreen look without a web font),
  through `site/_templates/sidebar/brand.html`; the logo alone (`--logo`) is the favicon.
- After the first look (owner, 2026-12-03: sidebar too loose, too bland): editor-tight sidebar
  rows, top-level entries in ink with only the current page pink (with the focused-tab bar),
  a pink-and-cyan bar under each title (the two screens), a line above each section, soft
  link underlines, code with the editor's line.
- A type's family is the family of the icon the editor shows for it (its own or its nearest
  base's), from a table in make_reference.py that a test keeps complete against
  `editor/icons/nodes/`. Family colours mark (a bar on the badge), never colour text.
- The node icons are copied from `editor/icons/nodes/` into `_static/icons/nodes/` when the
  build finishes (conf.py), not committed twice.
- Type pages follow Godot's class pages (owner, 2026-12-03): the editor's icon in the title;
  family badge and Inherits on one line; the summary, then `## Description` with the details.
  Each member in the details is a signature line instead of a heading (the link target; code
  font, types cyan and linked, keywords pink, name bold, `= default` for a property), then a
  property's setter and getter as bullets (the setter's declaration read from the type's
  header, since docs.json only names it), the editor's facts (range, values), then the text.
  A thin line opens every entry (the first under a heading too); each section heading (h2,
  1.6em: Furo's was nearly a title) has a heavier line and more air, so sections read as parts of the page as in Godot. (A bar
  behind each signature was tried and judged too distracting.)
  Sections use Godot's names and kinds: Properties, Signals, Methods (every function a script
  calls or overrides, registered with DL_METHOD or not; virtual ones say so in their signature;
  the DL_METHOD ones note that a scene file can connect a signal to them), Structs (structs
  declared in the type and their fields), then "... descriptions" for each. MyST's attrs_block /
  attrs_inline carry the classes.
- Icons are Markdown images naming `editor/icons/nodes/`; Sphinx copies them (no copy step).
- The reference index shows a table per group (icon, name, first sentence); its toctrees are
  hidden and only feed the sidebar.

