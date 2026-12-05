# The docs site and DS onboarding plan (agreed in outline 2026-12-02)

An online manual for duality, built from the same `///` comments as the editor's Docs panel, plus
an onboarding course that teaches the DS hardware to game developers who know Godot but have
never heard of VRAM banks or OAM.

**One piece per session.** To catch up, a session reads: this file's *Status*, *Decisions* and
*Catching up*, its own piece, and only the files the piece names. At the end it updates *Status*
(one line), records new decisions here, and waits for the owner's approval to commit. The 3D plan
(docs/3d-plan.md) runs alongside: the two don't share files, so their sessions can alternate.

## Status

| Piece | State |
|---|---|
| S-1 site scaffold | done 2026-12-03 (approved): `site/` (conf.py, requirements.txt, index.md, placeholder sections), `site/make.py` (setup / serve / build / reference), Python 3.14 venv in `site/.venv` |
| S-2 class reference generator | done 2026-12-03 (approved): `tools/make_reference.py` (+ `--test`, 14 tests); 42 types, 9 function pages, enums; build has no warnings and all 6234 reference links resolve |
| S-3 walkthrough pages in the site | not started |
| S-4 look and theme | done 2026-12-03 (approved): editor colours, logo and favicon in `site/conf.py` (`site/_static/logo.svg`, `lockup-light.svg`, `lockup-dark.svg` from `docs/media/make_banner.py`; `site/_templates/sidebar/brand.html`); IBM Plex web fonts; code colours in `site/_ext/duality_pygments.py`; family badges and node icons in `tools/make_reference.py` (17 tests), reference index as tables; `site/_static/site.css` |
| S-5 getting-started guide | not started |
| R-1 longer type descriptions | done 2026-12-03 (approved): all 42 type blocks, 2.4 -> 10 sentences on average; site builds without warnings. Walkthrough errors found on the way (not fixed here): art.html shows `setFrame(3)` (Sprite2D has a `frame` field) and its section 8 says image layers can't rotate or scale; sound.html section 7 says every effect may be cut short (only `audio::play`'s are; a node's aren't) |
| O-0 onboarding plan in detail (numbers, sources, widgets) | done 2026-12-03 (awaiting approval): `docs/onboarding-outline.md` (sections, widgets, defaults, settings, examples per chapter), `site/onboarding/numbers.md` (every number with its GBATEK section), `site/onboarding/glossary.md`; draft table below corrected |
| W-1 widget kit | done 2026-12-03 (awaiting approval): `site/_static/widgets/` (`kit.js`, `kit.css`, `vram-banks.js` for O-3, `kit-demo.js`), `site/widget-kit.md` (orphan page: how to embed and write a widget, both demos); loaded from `conf.py` |
| O-1 the machine at a glance | done 2026-12-03 (awaiting approval): `site/onboarding/machine.md`; rewritten as an essay after the owner's first read; `site/onboarding/index.md` in the same voice; widgets `ds-schematic.js` (clickable parts), `frame-time.js` (with a small screen drawn line by line), `memory-speed.js`, `fixed-point.js` (their styles in `kit.css`); glossary + clock, cycle, IPC FIFO (DSi mode corrected: duality's DS builds run in DSi mode on a DSi); example `examples/course/01-machine` (builds without warnings) |
| O-2 two screens, two 2D engines | done 2026-12-03 (approved): `site/onboarding/screens.md` (linked from the course index); widget `two-engines.js` (the engines' layers and sprites wired to the screens; toggles swap the screens and put a sprite on both; styles in `kit.css`); example `examples/course/02-screens` (two Single scenes, 3D on the main engine, a Swap button; DS and PC build without warnings, PC host runs; not yet seen on screen); no new glossary terms |
| O-3 VRAM | done 2026-12-03 (approved): `site/onboarding/vram.md` (linked from the course index), built on W-1's `vram-banks.js` (its texts freed of "X: phrase" wording); quotes the converter's real error for an Image layer under the "3D" recipe; no new glossary terms; example `examples/course/03-vram` (four top Single scenes, one per built-in recipe, Left/Right; a bottom report from `screen_plan::vram()` in debug text, since "3DAllVram" leaves the sub engine 32 KB and Labels need 48; DS and PC build without warnings; not yet run) |
| O-4 backgrounds and tile maps | done 2026-12-03 (awaiting approval): `site/onboarding/backgrounds.md` (linked from the course index); widgets `tile-map.js` (a picture cut into tiles, repeats and mirrors merged, speckles, click a cell to light its tile's uses, count against 1023), `bg-scroll.js` (a layer moved, turned and scaled, drawn from the six registers' integers, which it shows), `bg-memory.js` (the screen plan's layout, the same rules as `layoutVram`, with the memory size as a choice; replaces screen-plan.html's copy, which lacked the size); styles in `kit.css`; glossary + display mode, extended layer, register, text layer, tile pool; numbers + rotation registers, map entry; example `examples/course/04-backgrounds` (Tiled map scrolling over a sky on top, a turning dial over a 768-tile painting below, tile counts read from the art; art from its `make_art.py`; DS and PC build without warnings, PC host ran 4 s under SDL's dummy driver without a panic; not yet seen on screen). The outline's "import settings of a background image" has nothing to cover (no background-only settings exist); the pool is 1023 for pictures (tile 0 blank) |
| O-5 sprites | done 2026-12-03 (approved; **the per-line count is still to be measured on a DSi**, the chapter says "measurement pending" and the README has a table to fill in): `site/onboarding/sprites.md` (linked from the course index); widgets `rotation-settings.js` (a turret firing in 8, 16, 32 directions or any angle; bullets share settings, past 32 the oldest are drawn upright; replaced a 128-entry counter that added nothing to the text), `sprite-memory.js` (from ds-video.html section 3: images copied once per screen, first fit, the 16 KB fragmentation case with the engine's real panic text), `line-budget.js` (a game screen drawn line by line in table order until each line's time runs out, with a per-line graph; spinning enemies make the boss lose strips; GBA figures from GBATEK until measured, `data-budget` takes the DS figure). Owner's rule after the first draft: a widget must show a consequence the text can't (a picture going wrong), not a counter filling; `sprite-sizes.js` and a 128-entry table widget were dropped for that; styles in `kit.css`; glossary + bitmap sprite, double size, fragmentation; numbers: the GBA's line budget added to the per-line row; example `examples/course/05-sprites` (a comb of up to 144 sprites on the same lines, sprite i's 2-pixel bar at x = 2i, width 8-64 and mirrored as controls, the renderer's counts and the GBA's prediction on the bottom; textures procedural; DS and PC build without warnings, PC host ran 4 s under SDL's dummy driver without a panic; not yet seen on screen). Found on the way: duality draws a mirrored sprite (negative scale) through a rotation matrix with double size, never the OAM flip bits, so flips cost a matrix and 4x the line time |
| O-6 colour and palettes | done 2026-12-04 (approved): `site/onboarding/colour.md` (linked from the course index); widgets `colour-depth.js` (a night sky and a shaded ball as drawn and rounded to 15 bits, as the converter rounds; banding and merged shades), `palette-recolour.js` (from ds-video.html section 4: four enemies from one 16-colour palette, click an entry to recolour, flash / team colours / a belly cycle, and a toggle giving the right two a copy), `palette-slots.js` (a screen's 16 palettes for 16-colour sprites filled by images and tinted copies; past 16 a tinted enemy is drawn untinted and a new image stops the game with the engine's real panic text; two shared team tints need two copies); styles in `kit.css`; glossary + banding, dither, palette cycle, palette slot; example `examples/course/06-palettes` (one creature four ways: drawn, two team tints, a cycling copy; A flashes one red through a tween, Up adds creatures in new tints until they come out untinted; bottom screen counts slots, copies and untinted; art from `make_art.py`; DS and PC build without warnings, PC host ran 4 s under SDL's dummy driver without a panic; not yet seen on screen). The outline's "import settings (colours, bpp)" don't exist: the colour count alone picks 16 or 256 colours, and the chapter says so |
| O-7 layering, transparency and windows | done 2026-12-04 (approved): `site/onboarding/layers.md` (linked from the course index); widgets `layer-order.js` (a top-down path past two trees: a whole layer has one priority, so the character is drawn over a trunk it stands behind; trunks as y-sorted sprites fix it), `translucency.js` (a ghost, coins and a lake by the DS's rules beside Godot's: coins under a see-through ghost vanish, the lake takes the ghost's level, a dim makes the lake solid and leaves the ghost undimmed), `cave-windows.js` (lanterns as windows in a dimmed cave: the third shaped one stays dark; the sprite window lights any number), `line-effects.js` (from compositor.html section 5: a WaveEffect lake whose boat doesn't ripple, a PerspectiveEffect floor whose flag doesn't move; per-line readout; animates only while on screen); all four driven through every control in a Node smoke test without errors, not yet seen in a browser; style `.dsw-le-stack` in `kit.css`; glossary + alpha blending, backdrop, line effect, mosaic, sprite window; numbers + sprites in blending, registers changed per line; example `examples/course/07-layers` (a garden: ground and trunk on Back, crown on Front, walker, ghost over coins, an Ellipse window on the walker, night by a tween on `fade`, a WaveEffect river, Y adds lanterns until one is left out; counts on the bottom in debug text; DS and PC build without warnings, PC host ran 5 s under SDL's dummy driver without a panic; not yet seen on screen) |
| O-8 3D | done 2026-12-05 (awaiting approval; **the per-line limit is still to be measured on a DSi**, the chapter says "measurement pending" and the example's README has the table): `site/onboarding/3d.md` (linked from the course index); widgets `polygon-budget.js` (balls on a floor through a model of the polygon and vertex memories: past 2048 / 6144 the balls sent last lose faces and vanish wherever they stand, and flicker as the camera turns; strip sharing as the PC's polygon_list), `line-cache.js` (a band of quads over the same lines drawn through the 48-line cache: a tall band drains it and the lines below come out late, hatched since the symptom is unmeasured; GBATEK's cache and line time, placeholder costs taken from `data-polygon-cycles` / `data-pixel-cycles`), `texture-memory.js` (textures entering and leaving a scene, placed by a copy of texture_memory.cpp's rules per recipe, refused with the engine's real panic text, including the compressed sky under "3D" with 128 KB free and fragmentation), `capture-frames.js` (both screens by capture stepped a frame at a time; not built in duality yet, 3D-15); all four driven in a Node smoke test, not yet seen in a browser; glossary + back face, depth buffer, edge marking, fog, geometry engine, line cache, mesh, rendering engine, texel, texture slot, toon shading; numbers + line cache, line time, vertex range. Engine: `platform::threeDLoad()` (platform.h; DS reads RAM_COUNT when the send ends, RDLINES_COUNT and DISP3DCNT bits 12-13 in VBlank, acknowledging them; PC fills counts, busiest line and overflow; `gx_control::LINE_UNDERFLOW`, `RAM_OVERFLOW`); 745 tests pass. Example `examples/course/08-3d` (a turning ball, a Label over it, a `QuadStack` of raw quads over the same lines: Up/Down 4, R/L 256, Left/Right width, A height; bottom screen reports polygons, vertices, lines ahead, late frames, frames over 2048; DS and PC build without warnings, PC host ran 5 s with 2200 quads under SDL's dummy driver without a panic; not yet seen on screen) |
| O-9 .. O-11 chapters | not started |
| H-1 hosting | later (repo is private; local preview until then) |
| X-1 the engine in the browser (WebAssembly) | later, optional |

## Catching up

1. Read *Status* to see which piece is next; *Order* gives the sequence.
2. Read *Decisions* (both lists). Don't reopen a made decision without a reason that is new.
3. Read your piece's section. It names the files to read; read only those.
4. To preview the site (once S-1 exists): the command S-1 records under *Commands* below.
5. The audience rules for every page a reader sees are under *Writing rules*. They differ from
   the engine walkthroughs in `docs/`.
6. End of session: one line in *Status* (date, what was built, where), new decisions here, then
   ask the owner to look and approve before committing.

## Commands

From the repo root, with any Python 3 (`site/make.py` reruns itself in `site/.venv`):

| What | Command |
|---|---|
| Once: the environment (Sphinx, MyST, Furo, sphinx-autobuild, pinned in `site/requirements.txt`) | `py site/make.py setup` |
| Live preview at http://127.0.0.1:8000, rebuilt when a page or an engine header changes | `py site/make.py serve` (`--port N`) |
| The whole site into `build/site/html/` | `py site/make.py build` |
| Only the reference pages (`site/reference/`, generated, not committed) | `py site/make.py reference` |
| The generator's tests | `python tools/make_reference.py --test` |

The reference needs `build/tools/dldoc.exe` (any game's build makes it; libclang's DLLs come from
`C:\msys64\ucrt64\bin`, which make.py puts on PATH) and a game's `registry.json`: the newest
`examples/*/build/registry.json`, or `--registry FILE`. dldoc reruns only when a file under
`duality/` is newer than `build/site/docs.json`. A type missing from the registry (a game not
rebuilt since the type was added) is a warning; its page then lacks inheritance and defaults.

## Decisions

Made (2026-12-02):
- **An existing site system, not a hand-written one.** Godot's model: the engine extracts its own
  docs (Godot: `--doctool` -> XML; us: `dldoc` -> docs.json), a small script turns them into
  pages (Godot: `make_rst.py` -> reStructuredText; us: a script -> Markdown), and Sphinx builds the
  site. We already have the first step.
- **Sphinx + MyST + Furo.** Sphinx builds the site; MyST lets pages be written in Markdown instead
  of reStructuredText; Furo is the theme (plain, modern, light/dark, readable line length). Not
  Godot's Read the Docs theme (dated), not MkDocs Material (the default look of half the internet).
  All Python: no Node toolchain.
- **One source for editor and website.** The class reference is generated from docs.json, never
  written by hand. A doc fix is made in the `///` comment and shows up in both.
- **Engine API only on the site.** The reference is built with `dldoc --engine-root` and no game
  folders.
- **Two kinds of hand-written page, two audiences.** The walkthroughs in `docs/*.html` explain how
  the engine is built (for engine developers and the owner). The onboarding explains what the
  hardware lets a game do and what it costs (for game developers). The onboarding reuses
  walkthrough widgets where they fit, but its text is written for its own audience.
- **Local preview until the repo is public.** Sphinx's output is a plain folder of HTML, so the
  host can be chosen later (H-1) without changing anything else.
- **Interactive demonstrations first as browser widgets** (JavaScript, like the walkthroughs);
  the real engine compiled to WebAssembly is a later, optional step (X-1).
- **Each onboarding chapter has a small example project** the reader can open in the editor.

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

Made in O-0 (2026-12-03):
- The detailed outline is its own file, `docs/onboarding-outline.md` (a planning document, not a
  site page); each chapter session reads its section there.
- The numbers live on one site page, `site/onboarding/numbers.md`, grouped by topic, each row
  linking to its GBATEK section (`gbatek.htm#<anchor>`; all anchors checked against the page).
  Chapters link to a section of it instead of repeating sources.
- The glossary uses Sphinx's `{glossary}` directive, so chapters link terms with `{term}`.
  duality's own terms (screen plan, VRAM recipe) are in it, marked as duality's.
- Two numbers are not documented anywhere and are measured on a DSi before their chapter is
  approved: sprites per line (O-5) and 3D work per line (O-8).
- Example projects go in `examples/course/NN-name/`.

Made in O-5 (2026-12-03):
- A number still to be measured: the chapter says "(measurement pending)" where it goes, the widget
  uses the nearest documented figure (for sprites per line, the Game Boy Advance's), says whose it
  is, and takes the measured one through a `data-` option; the example's README has a table for
  the measurement.

Made in O-6 (2026-12-04):
- The course says what a duality limit does when reached in both forms a reader meets: an image
  without a palette slot stops the game (the panic text quoted), a tint without one is drawn
  untinted and counted by the monitor.

Made in W-1 (2026-12-03):
- A page embeds a widget as a plain HTML line in its Markdown, `<div data-widget="NAME" data-...>`
  with fallback text inside; `kit.js` (on every page, deferred) loads `widgets/NAME.js` once and
  calls the function it gave `dsw.define`, with the element's `data-` attributes as options.
- Classic scripts, not ES modules: browsers refuse modules over file://, and a built site should
  work opened from disk.
- Colours: Furo's variables for text, lines and surfaces (so S-4 reaches widgets), plus eight
  series colours with light and dark steps, picked from a colour-blind-checked palette, and
  `--dsw-bad` / `--dsw-good`. Text never wears a series colour; a passed limit says so in words too.
- A widget that copies engine rules names its source and says to keep the two the same
  (`vram-banks.js` copies `vram_recipe.cpp`'s ruleFor, placementOf, recipeProblem, assignVram).
- The kit's own page, `site/widget-kit.md`, is an orphan (built, not in the menus): it is for
  chapter authors.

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

Made in O-8 (2026-12-05, owner):
- A number to measure is measured by the chapter's own example: the engine exposes what the
  hardware reports (`platform::threeDLoad()`), the example piles work onto it and shows the
  readings, and its README has the table. The widget takes the result through `data-` options.
- A feature the hardware has and duality doesn't yet (3D on both screens by capture) gets its
  paragraph and widget in the chapter, saying plainly that duality doesn't do it yet.
- What happens when an undocumented limit is passed isn't drawn as a guess: the widget marks the
  place (hatched lines) and says the look is unmeasured.

Open (decided in the piece named):
- Whether walkthrough pages are restyled to the site's look or embedded as they are (S-3).
- Host: Read the Docs (versions per release, translations, previews of pull requests) or GitHub
  Pages (simpler; one version) (H-1). Read the Docs wins once there are releases to keep apart.

## Background (from the 2026-12-02 discussion)

How Godot does it:
- `godot --doctool` writes one XML file per class (`doc/classes/*.xml`); descriptions are edited in
  those files.
- `doc/tools/make_rst.py` turns each XML file into a reStructuredText page: inheritance, a
  description, then tables of properties, methods, signals, enums and constants, then each member
  in detail.
- Sphinx builds those pages together with the hand-written manual. Read the Docs hosts it because
  it builds one site per version (`stable`, `latest`, `4.3`, ...) and per language, which GitHub
  Pages doesn't do on its own.

What duality already has:
- `tools/dldoc` (libclang) reads the `///` comments and writes `build/docs.json`; the format and
  conventions are in `duality/tools/doc_extractor.h` (types, members with kind / summary / details /
  signature / setter, `@page` pages for free functions, inspector hints like `@range`).
- `editor/panels/docs_panel.cpp` shows it in the editor.
- Walkthrough pages in `docs/*.html`, each standalone with its own inline styles and widgets.

## Proposed layout

```
site/
  conf.py              Sphinx settings (MyST, Furo, colours)
  requirements.txt     sphinx, myst-parser, furo, sphinx-autobuild (pinned)
  index.md             the front page: what duality is, where to start
  getting-started/     install, first project, the editor (S-5)
  onboarding/          the DS course, one page per chapter (O-1 .. O-11)
  walkthroughs/        the docs/*.html pages, copied or restyled (S-3)
  reference/           GENERATED by S-2, not committed (in .gitignore)
  _static/
    widgets/           the widget kit and each chapter's widgets (W-1)
    site.css           theme overrides (S-4)
tools/make_reference.py   docs.json -> site/reference/*.md (S-2)
```

Output: `build/site/` (beside the other build output, not committed).

## Writing rules (onboarding and guides)

- The reader knows Godot and general programming, and nothing about the DS or graphics hardware.
- Every hardware term is defined where it first appears and is in the glossary (O-0 starts it):
  VRAM, bank, OAM, tile, palette, scanline, H-blank, V-blank, DMA, affine, fixed point, ...
  Acronyms are spelled out on first use.
- **Tone (owner, 2026-12-03): a blog post or lecture note, not a manual** (model:
  ciechanow.ski/bicycle). Casual, "you" and "we", one idea leading to the next; few headings;
  each widget placed where its idea comes up, with a line inviting the reader to try it. No
  summary of the page at its top, no "this chapter covers"; it ends by pointing to the next
  chapter, not by summing up. The five parts below are what a chapter covers, woven into the
  prose, never headings.
- **How O-1 does it** (owner approved the flow, 2026-12-03; `site/onboarding/machine.md` is the
  model to reread before writing a chapter):
  - Open from what the reader already knows (Godot) and where the DS differs; never announce
    what the page contains.
  - Sentence rhythm: mostly medium sentences, a long one rarely; no runs of same-length sentences.
    Paragraphs of 2-5 sentences, one idea each. **Very short sentences ("Either one.", "They
    aren't.", "Nothing moves.") at most once a chapter** (owner, 2026-12-03: O-2's first draft
    overused them); join the point to its neighbour with a colon, "but" or "because" instead.
  - Each section ends on a question or a consequence that leads into the next ("How many? For
    that we need to look at how the screen is drawn.").
  - The idea first in plain words, then its name ({term} link); the chapter's one headline
    number on a line of its own, in bold, once.
  - A widget is introduced by an action ("Drag the work past the end of the frame and watch:"),
    and the paragraph after it says what the reader just saw.
  - What duality does follows from the hardware in the same paragraph ("That's also why duality
    has no `delta`"), not in a section of its own; Godot habits that break are named head on
    (`delta`, `float`, allocating freely).
  - Caveats short and in brackets (a model, not a measurement). Contractions, "you" and "we".
  - **Recall, don't reintroduce** (owner, 2026-12-03): before writing, grep the earlier chapters
    for the chapter's terms, numbers and settings. What an earlier chapter already named, showed or
    had the reader do is brought back as a memory ("Remember the screen plan from chapter 3's
    error?"), not defined again as new; the new chapter adds what was deferred to it.
  - **No "X: short phrase" sentences** (owner, 2026-12-03: an AI-ism). Not "The work fits: a new
    picture every frame", but "The work fits in one frame, so the screen gets a new picture 59.83
    times a second." Join with "so", "because", "and", or make two sentences. A colon only
    before a list, a widget, or a number set on its own line. Same in widget text and titles;
    titles are plain names ("Inside the DS"), not "Topic: instruction".
  - Ends with "Try it" (the example project, what to do and what to watch) and one line to the
    next chapter.
  - Draw whatever has a layout or a sequence (the machine's parts, a frame in time), and make it
    clickable or draggable when that teaches something.
  - **A widget earns its place by showing a consequence the text can't** (owner, 2026-12-03, on
    O-5's first draft): a picture going wrong the way it would on the DS (bullets pointing the wrong
    way, strips missing from a sprite, an image refused with memory free). A slider driving a
    counter or a lookup the paragraph already states is not a widget; leave it as text.
  - **A widget's box never changes height while the reader uses it** (owner, 2026-12-03): text that
    rewraps must not move the page. `kit.js` (`holdHeight`) never lets a box shrink at a given
    width, and `kit.css` reserves three lines for `aria-live` text; widgets mark changing text
    `aria-live` and hide things with `visibility`, not `display` (site/widget-kit.md).
- Plain; no analogies that take a paragraph. Numbers over adjectives ("128 sprites per
  screen", not "a limited number").
- Every number comes with its source (a GBATEK section, or a measurement on hardware) in O-0's
  table; chapters link to it.
- Node names in PascalCase, as in Godot.
- Nothing in the README style rules is relaxed here: no AI-isms, plain wording.

## Pieces

### S-1 Site scaffold

Read: this file; `README.md` (for the front page's facts).
- Create `site/` as in *Proposed layout*, with `conf.py`, `requirements.txt`, `index.md` and one
  placeholder page per section so the sidebar shows the structure.
- Choose the Python (Windows venv or MSYS2) and record the commands under *Commands*: install,
  one-off build into `build/site/`, live preview (`sphinx-autobuild`).
- `.gitignore`: `build/site/`, `site/reference/`, the venv.
- Done when: the owner opens the local preview and sees the empty structure.

### S-2 Class reference generator

Read: `duality/tools/doc_extractor.h` (the docs.json format), `tools/dldoc/main.cpp` (its command
line), one `build/docs.json` (e.g. `examples/showcase/build/docs.json`) for the real shape.
- Run `dldoc` with only `--engine-root` to get the engine's docs.json (into `build/site/`).
- `tools/make_reference.py`: one Markdown page per type and per `@page`, Godot's layout:
  - title; "Inherits: Node2D < Node" with links; summary; details;
  - tables: properties (type, name, default), methods (signature), signals, enums;
  - then each member in detail (summary + details, setter named for accessors);
  - "Defined in: `nodes/2d/sprite2d.h:34`" (a GitHub link once H-1 decides the host);
  - cross-links: a type's name in a signature or in backticks becomes a link.
- An index page grouped like the editor's add-node dialog (2D, 3D, GUI, audio, ...), and the
  `@page` pages under "Functions".
- Inspector hints (`@range`, `@group`, ...) are not shown, except `@range` as "range 0..90".
- Tests: a small docs.json fixture -> expected Markdown, run by the script's own `--test` or
  pytest (decide; keep it out of `tools/test.cmd` unless cheap).
- Done when: every engine type has a page, links resolve (Sphinx reports none broken), and the
  owner has looked at Sprite2D, AnimatedSprite2D and the Input page.

### S-3 Walkthrough pages in the site

Read: two walkthroughs (`docs/scenes.html`, `docs/ds-video.html`) to see how they are built.
- Decide: copy each page in unchanged (Sphinx `html_extra_path`, linked from the sidebar) or move
  its text into Markdown with the widgets embedded. Recommendation: unchanged first; restyle only
  pages the onboarding links to often.
- Keep `docs/` as the source; the site copies at build time (no second copy in git).
- Type pages link their walkthrough as the Docs panel does: the type -> page table is
  `WALKTHROUGHS` in `editor/panels/docs_panel.cpp` (a type without one uses its base's). Share it
  rather than copy it (e.g. a `@walkthrough` tag in the `///` block, read by dldoc).
- Done when: every walkthrough opens from the site and its widgets work.

### S-4 Look and theme

Read: `docs/editor-identity.html` (the editor's colours and the node family colours).
- Furo's colour variables set to the editor's accent; node family colours used for the type badges
  in the reference (2D, 3D coral `#ff8f5c`, GUI, audio, ...); the node icons from
  `editor/icons/` beside type names.
- System font stack for text, a monospace one for code; no web fonts unless the owner asks.
- Nothing decorative: no gradients, hero banners or card grids.
- Done when: the owner approves the look on a reference page, an onboarding page and the front page.

### R-1 Longer type descriptions

Why: members already match Godot's length (1.3 sentences on average; Godot 1-2), but type
descriptions averaged 2.4 sentences against Godot's several paragraphs. The text goes in each
type's `///` block (above `class X`), so the editor's Docs panel and the site gain it together.

Rules for each block:
- The first line stays the one-line summary (tables and tooltips show it); change it only if wrong.
- Then 3-5 short paragraphs, about 6-12 sentences: what the type is for and when to pick it over
  its neighbours; how it's used (scene set-up, then a short C++ example with the engine's real API:
  actions, tweens, signals); the DS limits and costs a game can act on (counts, per screen, memory),
  with numbers only where the code or a walkthrough states them; related types.
- Names in backticks (`moveAndSlide()`, `Camera2D`) become links on the site. An example is lines
  indented four spaces after `///`. Paragraphs are separated by a bare `///`.
- CLAUDE.md's doc rules hold: what it does, units, limits the user can act on; no internals; no
  mention of Godot. Plain wording, British spelling as elsewhere. A DS term is explained where it
  first appears (the reader knows an engine, not the DS).
- Every function or property named must exist (checked against the header); every claim against
  the code or the type's walkthrough page.
- Done when: every type has its block, the site builds without warnings, the editor's Docs panel
  shows them, and the owner has read a sample from each group.

### S-5 Getting-started guide

Read: `README.md`, CLAUDE.md's *Commands*, `examples/showcase`.
- Install (BlocksDS through MSYS2, the editor), a first project, running on melonDS and the PC
  host, the editor's panels, a first script. Short; links into onboarding and reference.

### O-0 Onboarding plan in detail

Read: this file; `docs/ds-video.html`, `docs/3d.html` (sections on limits), `docs/screen-plan.html`;
GBATEK as needed.
- Turn *Onboarding chapters* below into a full outline: for each chapter its sections, every number
  with its GBATEK section (or "measured on DSi"), the widgets it needs, the example project, and
  which duality default and which setting it explains.
- Start the glossary (`site/onboarding/glossary.md`).
- Check each number in the draft tables below; mark wrong ones fixed in this file.
- Done when: the owner approves the outline. No chapter text yet.

### W-1 Widget kit

Read: the widgets in two walkthroughs (how they are written today).
- Shared JavaScript + CSS in `site/_static/widgets/` for what every widget needs: a pixel canvas
  drawn at integer scale, a memory map (bars of bytes with labels), a counter against a limit
  (fills, turns red past it), sliders and toggles, light/dark colours from the theme.
- How a Markdown page embeds a widget (a MyST raw HTML block with a `<div data-widget=...>`).
- No framework; plain modules. Library only if it earns its place (vendored, credited).
- Done when: one demo widget (the VRAM bank map of O-3) runs inside a page.

### O-1 .. O-11 Chapters (one per session)

Each chapter covers the same five things, in the prose and not as headings (see *Writing rules*):
1. **What the hardware has**, from nothing, terms defined.
2. **The budget**: the numbers, each linked to its source.
3. **Interactive demonstration(s)** showing the limit reached.
4. **What duality does by default**, and when that stops being enough.
5. **The setting to change** (editor panel, node property, `project.json`), linked to the
   reference; then the example project.

Read for each: its row below, O-0's outline for it, the walkthrough page named, and the engine
headers that page names.

## Onboarding chapters (draft; O-0 verifies every number)

| # | Chapter | Limits and facts to cover | Walkthrough to draw on |
|---|---|---|---|
| 1 | The machine at a glance | ARM9 at 67 MHz runs the game, ARM7 at 33 MHz runs sound, input and Wi-Fi; 4 MB main RAM (16 MB on DSi; ARM9 at 134 MHz in DSi mode, **fixed: was 133**); small fast memories (ITCM 32 KB, DTCM 16 KB); 59.83 frames a second, so 1,120,380 ARM9 cycles per frame; no floating-point unit, hence fixed point (`fx12`); no heap allocation during gameplay | ds-video.html, pc-host.html |
| 2 | Two screens, two 2D engines | Each screen 256x192; the Main and Sub 2D engines and which screen each draws; the Main engine is the more capable one (3D, more VRAM); swapping which screen is which; per-screen scenes in duality | scenes.html, screen-plan.html |
| 3 | VRAM | 656 KB in nine banks A-I (A-D 128 KB, E 64, F 16, G 16, H 32, I 16); a bank is given one job at a time (Main backgrounds, Sub sprites, textures, ...); not every bank can do every job; the screen plan and VRAM recipes choose for you; what overflows and the error you see | screen-plan.html, 3d.html (recipes) |
| 4 | Backgrounds and tile maps | 4 background layers per engine; text (tiled), affine (rotate/scale) and bitmap layers and which slots allow which; tiles 8x8; map sizes; tile and map memory per engine; scrolling is free | tilemaps.html, compositor.html |
| 5 | Sprites | OAM: 128 sprites per engine; sizes 8x8 to 64x64 in fixed shapes; 32 rotation/scale parameter sets per engine; sprite tile memory; the per-scanline drawing budget (too many on one line and some vanish; **fixed:** GBATEK gives only the GBA's figure, so measure on a DSi); bitmap sprites; sprites drawn through 3D (3D-8) | art.html, ds-video.html |
| 6 | Colour and palettes | 15-bit colour (32 levels per channel); 16-colour and 256-colour images; one 256-colour palette for backgrounds and one for sprites per engine, extended palettes beside them; what art import does to an image | art.html |
| 7 | Layering, transparency, windows | Priorities; blending works between two chosen layers only; fades by brightness; windows (two rectangles and an object window); per-scanline effects through H-blank; what `modulate` and transitions cost | compositor.html, transitions.html |
| 8 | 3D | One 3D engine, on the Main engine, shown as background layer 0; 2048 polygons and 6144 vertices per frame; a per-line limit (**fixed:** GBATEK's 48 is a line cache, not a polygon count; no count is documented, measure); texture memory from banks (up to 512 KB) and texture palettes; the formats; fog, toon, edge marking; 3D on both screens by capture and what it costs | 3d.html |
| 9 | Sound | 16 hardware channels (some square-wave or noise); played by the ARM7; samples in RAM vs streamed music; the microphone | sound.html, streaming.html |
| 10 | Time and memory | The frame budget in practice; what the resource monitor (F4) shows; measuring on hardware, not the PC; pools and bump allocators; when the PC host and the DS disagree | pc-host.html |
| 11 | Input and saves | Buttons, the touch screen (bottom only), the lid, the on-screen keyboard; save memory types and sizes (**fixed:** EEPROM also 128 KB, FRAM also 8 KB; duality saves to SD files, so one table only); duality's save data | keyboard.html, save-data.html |

The numbers above are from memory in the 2026-12-02 discussion. O-0 checked each against GBATEK
(2026-12-03); the corrections are marked **fixed**, and the checked values are in
`site/onboarding/numbers.md`. The chapters work from `docs/onboarding-outline.md`, not this table.

## Later pieces

### H-1 Hosting

When the repo is public. Read the Docs (`.readthedocs.yaml`, versions per release) or GitHub Pages
(a workflow building with Sphinx). The reference needs `dldoc` (libclang) on the build machine:
either build it in CI (Windows runner + MSYS2, or Linux with the `clang` package) or commit the
engine's docs.json for the site build. Recommendation at the time of writing: commit the
generated engine docs.json (small, reviewable diffs), so the site build needs only Python.

### X-1 The engine in the browser

The PC host draws through SDL3 and models the DS's display hardware, so Emscripten could compile it
to WebAssembly: each chapter's example project running in the page, with the resource monitor
beside it. Large (file loading, audio, the build). Only after the chapters exist, and only if the
widgets fall short.

## Order

S-1 -> S-2 -> O-0 -> W-1 -> S-4 -> O-1 .. O-11 (one per session, in order) -> S-3 and S-5 when a
chapter first needs them -> H-1 when public -> X-1 if wanted.

S-1 and S-2 come first because they are small and give every later page a place to live. O-0
comes before any widget or chapter so the numbers are checked once.
