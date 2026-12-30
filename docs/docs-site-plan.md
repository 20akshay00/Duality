# The docs site and DS onboarding plan (agreed in outline 2026-12-02)

An online manual for duality, built from the same `///` comments as the editor's Docs panel, plus
an onboarding course that teaches the DS hardware to game developers who know Godot but have
never heard of VRAM banks or OAM.

**Being reworked since 2026-12-24:** docs/docs-overhaul-plan.md changes the menu, the audience (no Godot
knowledge assumed) and the writing rules that mention Godot. It wins where the two disagree.

**One piece per session.** To catch up, a session reads: this file's *Status*, *Decisions* and
*Catching up*, its own piece, and only the files the piece names. At the end it updates *Status*
(one line: date, commit, pending checks; file lists belong in the commit), records new decisions here
(ones only its own piece needs go to docs-site-decisions-done.md), gives memory one line at most, and
waits for the owner's approval to commit. The 3D plan
(docs/3d-plan.md) runs alongside: the two don't share files, so their sessions can alternate.

## Status

One line per piece: when, commit, pending checks. What a piece built: its commit and its pages.

| Piece | State |
|---|---|
| S-1 site scaffold, S-2 class reference generator | done 2026-12-03, 3e887a3 |
| S-3 internals pages (site/internals/) | done 2026-12-22: 18 pages (13-18 added for features built since the index was planned), awaiting owner's review; layers.md reviewed 2026-12-06. architecture.md archived to docs/archive/ (its roadmap moved to docs/roadmap.md, the editor's known limitations to docs/editor-plan.md section 12; references repointed to the internals pages) |
| S-4 look and theme | done 2026-12-03, 4454a52 + 9f0ed6e |
| S-5 getting-started guide | done 2026-12-06 (site/getting-started/index.md, one page); owner to try the first-project and first-script steps in the editor |
| S-6a tutorial: Shelf Life (2D, both screens) | merged 2026-12-22 (485888e2): site/tutorial/ (index + 4 chapters), starter `tutorials/shelf_life_start` (art, sounds, project.json), finished `tutorials/shelf_life` (art drawn by its make_art.py; replays/sweep.txt plays to game over). Site builds; the only warning left is MessageLog missing from this worktree's stale example registry. Owner to follow it from the starter on melonDS |
| S-6b tutorial: lantern courtyard (3D top, 2D HUD below) | merged 2026-12-23 (37aad1c9): site/tutorial-3d/ (index + 4 chapters), starter `tutorials/lantern_courtyard_start`, finished `tutorials/lantern_courtyard` (models by its Blender scripts, on examples/hedge_wizard's kit; mystic mood and a new lamplighter character, owner's choices; replays all_five.txt (wins) and caught.txt). Plays through on the PC host; melonDS replay: 1 dropped frame in its worst second, at most 1460 polygons. Site builds without warnings. Chapters 2-3's in-between code not compiled on its own. Found: a particle layer that gets no room in the pool (blocks of 32) draws nothing without a warning; the editor has no field for a scene's own VRAM recipe (the end scene needs "2D"). Owner to review and follow it from the starter on melonDS |
| S-7 feature map | written 2026-12-23 (site/features.md, branch s7-feature-map in ../duality-buildspeed); eleven groups (the plan's seven plus 2D, 3D, timing and animation, menus and touch, testing and shipping); internals sections for engine developers (layers, nodes, the editor, the build) left out; links to internals where no guide, tutorial or reference page exists (3D on both screens, idle frames, the power button, replays, crash reports); owner to read it |
| G-1 guide: enemies that find their way (navigation) | written 2026-12-22 (branch g1-navigation-guide); owner to follow sections 2-6 in the editor and check both widgets; the two editor screenshots not taken yet |
| G-2 guide: conversations (ink and DialogueRunner) | planned 2026-12-22; written 2026-12-22 (site/guides/conversations.md, branch g2-conversations-guide in ../duality-buildspeed); owner to read it and try the talk scene; the Story panel screenshot not taken (the editor has no capture of its own) |
| G-3 guide: game data (tables, items, flags) | written 2026-12-22 (site/guides/game-data.md, branch g3-game-data); owner to read it and try the encounter and satchel scenes |
| G-4 guide: 3D art that looks good on a DS (baked light) | written 2026-12-22 (site/guides/baked-3d-art.md, branch g4-baked-art in ../duality-f10); owner to read it; Compressed4x4 on hardware and the DSi still unmeasured |
| R-1 longer type descriptions | done 2026-12-03, 433a7ee |
| O-0 onboarding plan in detail | done 2026-12-03, a460267 (docs/onboarding-outline.md, numbers.md, glossary.md) |
| W-1 widget kit | done 2026-12-03, a7665c6 (site/_static/widgets/, site/widget-kit.md) |
| O-1 the machine at a glance | done 2026-12-03, 0e7ffdc + 857d375 |
| O-2 two screens, two 2D engines | done 2026-12-03, 04dbd78 |
| O-3 VRAM | done 2026-12-03, 90f0f86 |
| O-4 backgrounds and tile maps | done 2026-12-03, 8c2114a |
| O-5 sprites | done 2026-12-03, 553f51a; **sprites per line to be measured on a DSi** (chapter says the numbers are the Game Boy Advance's; table in the example's README) |
| O-6 colour and palettes | done 2026-12-04, 8faf295 |
| O-7 layering, transparency and windows | done 2026-12-04, 0e1574c |
| O-8 3D | done 2026-12-05, 6a63b82; approval waits on **the per-line limit measured on a DSi** (same pattern as O-5) |
| O-9 sound | done 2026-12-06, f908280 (facts lists for O-10, O-11: 5440f9a); owner to check the three widgets and `09-sound` on melonDS / a DS |
| O-10 time and memory | done 2026-12-06, b23e25a; owner to check `heap-vs-pool`, `unaligned-load` and `10-budget` on melonDS / a DS |
| O-11 input and saves | done 2026-12-06; owner to check `touch-calibration`, `save-versions` and `11-input-save` on melonDS / a DS; **a store's time on a DSi** to measure (table in the example's README) |
| H-1 hosting | GitHub Pages; workflow written 2026-12-30 (`.github/workflows/pages.yml`), not yet run on GitHub: it skips itself while the repo is private |
| X-1 the engine in the browser (WebAssembly) | later, optional |

Walkthrough errors found in R-1, not fixed yet: art.html shows `setFrame(3)` (Sprite2D has a `frame`
field) and its section 8 says image layers can't rotate or scale; sound.html section 7 says every effect
may be cut short (only `audio::play`'s are; a node's aren't), and its widget cuts the effect nearest its
end (Maxmod's mmAllocChannel takes the lowest-numbered released one, as O-9's `sound-channels.js` does).

## Catching up

1. Read *Status* to see which piece is next; *Order* gives the sequence.
2. Read *Decisions* (both lists). Don't reopen a made decision without a reason that is new.
3. Read your piece's section. It names the files to read; read only those.
4. To preview the site (once S-1 exists): the command S-1 records under *Commands* below.
5. The audience rules for every page a reader sees are under *Writing rules*. They differ from
   the engine walkthroughs in `docs/`.
6. End of session: one line in *Status* (date, commit, pending checks), new decisions here, then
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
| The navigation guide's JavaScript search against the engine's numbers | `node tools/test_navigation_widgets.js` |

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

The scaffold, generator and theme decisions (S-1, S-2, S-4): docs-site-decisions-done.md.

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

Made in O-8 (2026-12-05, owner):
- A number to measure is measured by the chapter's own example: the engine exposes what the
  hardware reports (`platform::threeDLoad()`), the example piles work onto it and shows the
  readings, and its README has the table. The widget takes the result through `data-` options.
- A feature the hardware has and duality doesn't yet (3D on both screens by capture) gets its
  paragraph and widget in the chapter, saying plainly that duality doesn't do it yet.
- What happens when an undocumented limit is passed isn't drawn as a guess: the widget marks the
  place (hatched lines) and says the look is unmeasured.

Made in O-10 (2026-12-06):
- The outline's "still of the monitor" widget was dropped: a labelled picture shows no consequence,
  so the monitor's rows are prose. Its place went to `unaligned-load` (the DS misplacing an enemy
  read from a misaligned address), which does.

Open (decided in the piece named):
- Host: GitHub Pages for now (simpler; one version, always main) (H-1, 2026-12-30). Read the Docs
  (versions per release, translations, previews of pull requests) wins once there are releases to
  keep apart.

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
  conventions are in `duality/asset_pipeline/source_code/doc_extractor.h` (types, members with kind / summary / details /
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
  guides/              one task each, for a reader who has done getting-started (G-1 first)
  onboarding/          the DS course, one page per chapter (O-1 .. O-11)
  internals/           how the engine works inside, for engine developers (S-3)
  reference/           GENERATED by S-2, not committed (in .gitignore)
  _static/
    widgets/           the widget kit and each chapter's widgets (W-1)
    site.css           theme overrides (S-4)
tools/make_reference.py   docs.json -> site/reference/*.md (S-2)
```

Output: `build/site/` (beside the other build output, not committed).

## Writing rules (onboarding and guides)

- The reader has programmed a little and knows neither Godot nor the DS. Where Godot may be named, how pages
  open and how code is shown: docs-overhaul-plan.md, *Rules for every page*.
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
  - Open from the game or the problem the chapter is about; never announce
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
    has no `delta`"), not in a section of its own; habits from PC programming that break are named
    head on (`delta`, `float`, allocating freely).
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
  - **A widget earns its place by showing a consequence the text can't** (stricter since V-1b of
    docs-overhaul-plan.md) (owner, 2026-12-03, on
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

Read: `duality/asset_pipeline/source_code/doc_extractor.h` (the docs.json format), `tools/dldoc/main.cpp` (its command
line), one `build/docs.json` (e.g. `examples/showcase/build/docs.json`) for the real shape.
- Run `dldoc` with only `--engine-root` to get the engine's docs.json (into `build/site/`).
- `tools/make_reference.py`: one Markdown page per type and per `@page`, Godot's layout:
  - title; "Inherits: Node2D < Node" with links; summary; details;
  - tables: properties (type, name, default), methods (signature), signals, enums;
  - then each member in detail (summary + details, setter named for accessors);
  - "Defined in: `nodes/2d/canvas/sprite2d.h:34`" (a GitHub link once H-1 decides the host);
  - cross-links: a type's name in a signature or in backticks becomes a link.
- An index page grouped like the editor's add-node dialog (2D, 3D, GUI, audio, ...), and the
  `@page` pages under "Functions".
- Inspector hints (`@range`, `@group`, ...) are not shown, except `@range` as "range 0..90".
- Tests: a small docs.json fixture -> expected Markdown, run by the script's own `--test` or
  pytest (decide; keep it out of `tools/test.cmd` unless cheap).
- Done when: every engine type has a page, links resolve (Sphinx reports none broken), and the
  owner has looked at Sprite2D, AnimatedSprite2D and the Input page.

### S-3 Internals pages (replaces copying the walkthroughs; owner, 2026-12-06)

The walkthroughs moved to `docs/learning/` as study notes that are not kept in sync. The site gets
short internals pages instead, written to docs/writing-guide.md, one per session, in the order of
`site/internals/index.md`. Each page describes the design as it is now and ends with its folders.
- Sources: the current-state sections of docs/archive/architecture.md (Layers .. Debug tools), the decisions
  in its Phase sections and in `*-decisions-done.md`, and the code. Check claims against the code.
- Decisions go on the subsystem's page (chosen, why, rejected alternative and its cost); a page
  `decisions.md` lists the cross-cutting ones.
- When every page exists, architecture.md's current-state sections are deleted (its Phase log is
  already in docs/learning/phase-log.md, moved 2026-12-21), and AGENTS.md points at the internals pages.
- Done when: every page in the index exists and architecture.md is retired.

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
- AGENTS.md's doc rules hold: what it does, units, limits the user can act on; no internals; no
  mention of Godot. Plain wording, British spelling as elsewhere. A DS term is explained where it
  first appears (the reader knows an engine, not the DS).
- Every function or property named must exist (checked against the header); every claim against
  the code or the type's walkthrough page.
- Done when: every type has its block, the site builds without warnings, the editor's Docs panel
  shows them, and the owner has read a sample from each group.

### S-5 Getting-started guide

Read: `README.md`, AGENTS.md's *Commands*, `examples/showcase`.
- Install (BlocksDS through MSYS2, the editor), a first project, running on melonDS and the PC
  host, the editor's panels, a first script. Short; links into onboarding and reference.

### S-6a, S-6b Tutorials: two small games from start to finish (added 2026-12-13, split 2026-12-22)

Decided with the owner (2026-12-22): two tutorials, read in order. They teach the way of working (the
node tree, scenes, scripts, actions, the build-and-run loop, the editor), not the feature list: dialogue,
items, flags, navigation, data tables and large maps stay in the guides. Each chapter ends with a game
that runs. Each step links to the reference page of what it uses. Art and sounds come ready-made in each
tutorial's starter project (only art, sounds and `project.json`); the finished game is kept as an example
to compare against (folder names chosen in the session). Pages in `site/tutorial/`, a toctree entry after
getting-started.

**S-6a Shelf Life (2D, both screens), the onboarding one.** Read: S-5's page, `examples/showcase`,
internals/scenes.md (the Dual layout), reference pages for Area2D, Timer, CanvasLayer, save-data.
Things fall from the top screen, through the gap, into the bottom screen, where the player catches them
in a basket moved with the D-pad or dragged with the stylus. Bad things cost a life; losing the last one
changes to a game-over scene; the save keeps the high score. In order: a project and its two screens as
one tall world; the basket on actions (`input.json`) and the stylus; a falling thing as its own scene,
instanced by a Timer; catching with an Area2D's signal; score and lives in Labels on a CanvasLayer; a
sound and a tween on a catch; the game-over scene and back; the high score as a `DL_SAVE` struct.

**S-6b Lantern courtyard (3D top, 2D HUD below).** Read: S-6a, `examples/hilltop` (scene `play`),
docs/baked-3d-art.md's summary, reference pages for CharacterBody3D, Camera3D / SpringArm3D, Path3D,
Area3D. Assumes S-6a and covers only what is new. The player collects lanterns in a small courtyard with
baked light while a wisp patrols; a touch button on the bottom screen flares the light and pushes the wisp
back; being caught changes to a "lost" scene; the save keeps the best time. In order: the ready-made
courtyard and its materials; a CharacterBody3D moving on actions relative to the camera; the camera that
follows; lanterns as Area3Ds; the wisp on a Path3D; the HUD on the other engine with the flare button;
lost scene and best time. Ends with "where next": G-1 makes the wisp chase, G-4 explains how the courtyard
was made, G-2 and G-3 for a character who gives the task.

Done when (each): `py site/make.py build` has no warnings; the owner has followed it from the starter
project to the finished game on melonDS.

### S-7 Feature map (added 2026-12-22)

One page, `site/features.md`, linked from the front page: what the engine can do, grouped by what a game
needs (moving and colliding, the two screens, talking, items and progress, levels, sound, the console).
One line a feature, linking to its guide, its tutorial step, or its reference page where neither exists.
No prose beyond a sentence a group. Read: docs/roadmap.md, internals/index.md, the guides' list.
Done when: every feature section of internals/ has a line, every link resolves, and the owner has read it.

### G-1 Guide: enemies that find their way (added 2026-12-13)

A guide page, `site/guides/navigation.md`, the first in a new `guides/` folder (one task a page; a
toctree entry in `site/index.md` after getting-started). The reader has done getting-started and knows
Godot's NavigationRegion3D and NavigationAgent3D; they want enemies that chase the player around walls,
in 2D or 3D. Writing rules as above (blog tone, no page summary, widgets only for consequences).

Read: archive/architecture.md, "Navigation" (G12a and G12b bullets); the `///` docs of NavigationRegion2D/3D and
NavigationAgent2D/3D (their reference pages are the guide's links); `examples/showcase` scene `chase`
with `source/chase.h`; `examples/hilltop` scene `play` with `source/bramble.h`;
`editor/canvas/view_3d/navigation_region_tool.h`; the widget kit (`site/widget-kit.md`).

The page's flow (prose, few headings):
1. **Where it differs from Godot.** The level is a grid of cells, not a navigation mesh; a 3D grid is
   baked by the build, not at run time; paths are found a few per frame from a shared budget, so a
   crowd of enemies starts moving over several frames instead of slowing the game. Each point leads
   into the next section.
2. **2D: a chase on a tile map.** Add a NavigationRegion2D beside the TileMapLayer (`tileMap`,
   `collisionMask`), a NavigationAgent2D under each enemy's CharacterBody2D with `targetNode` set to
   the player. The editor's tinted cells and the Ctrl+click path preview. Built on the showcase's
   `chase` scene.
3. **3D: placing the region.** Its position is the grid's corner; `columns`, `rows`, `cellSize`; the
   agent's size (`agentRadius`, `agentHeight`) matched to the enemy's capsule; `maxStep` and `maxSlope`
   for stairs and ramps; the build's line ("navigation play:Navigation: 32x32 cells ...") as the check
   that it baked. Built on the look test's `play` scene.
4. **Reading the grid in the editor.** The four colours; Bake after a model changes; Paint with the
   brush to fix the bake (a gap a door will close, a ledge to keep off); the Walk / Fly path preview.
5. **Walkers and fliers.** `mode`, `flyHeight`, gravity; the wisp crossing the ledge the walker climbs
   around.
6. **When the level changes at run time.** Moving bodies aren't baked: put them on a layer outside the
   region's `collisionMask` and close their cells with `setBlocked()`; the brambles as the worked
   example (closed at start, opened when burned).
7. **Your own movement.** `drivesBody` off and `desiredVelocity()` (knock-back, stopping to attack); the
   `reached` and `noPath` signals; a short code example each.
8. **What it costs.** `expansionsPerFrame` and the frame-time overlay's `nav` row (4.4 us a unit on
   the DS); memory per cell (ROM, RAM, the shared search memory); what to change when enemies start
   late or the frame runs over.
9. **What it doesn't do.** One radius per region (a second region for a big enemy), no floors above each
   other, no steering around each other. Then "Try it": the look test's replay
   (`walk_up_the_steps.txt`), and one line onward.

Widgets (each shows something going wrong; agree with the owner before building):
- **A door too narrow.** A small top-down room with a doorway; drag the agent's radius and watch the
  cells beside the walls close until the doorway shuts and the enemy's path goes the long way round or
  disappears. Teaches why `agentRadius` must match the body.
- **Ten enemies at once.** Ten dots set off together; drag `expansionsPerFrame` down and watch the
  last ones wait frames before moving, with a frame bar showing navigation's slice. Teaches the budget's
  trade-off. Both use the engine's search rules (8 neighbours, no corner cutting, string pulling)
  rewritten in JavaScript; a test against small grids from tests/core/test_navigation.cpp keeps them
  honest.

Pictures: two editor screenshots (the 3D cell colours on the look test, a painted stroke), taken by
the session with the editor's own capture, not hand-drawn.

Decided with the owner (2026-12-13): one page for 2D and 3D (2D is short and introduces the ideas 3D
builds on); the two widgets above; a `guides/` folder (S-6's tutorial is a separate, longer kind of page).

Made in G-1 (2026-12-22):
- The search is copied once, into `site/_static/widgets/navigation-search.js` (not a widget; both widgets load
  it). The engine's test `navigation_matches_the_site_widgets` and the Node test check the same exact
  numbers (expansions, frames, units, corners), so an engine change fails the C++ test first. Node is not
  part of `tools/test.cmd`.
- "A door too narrow" puts the enemy and player below the doorway: lined up with it, the path never comes
  near a wall and a small radius shows nothing wrong.
- "Ten enemies at once" offers budgets 16, 50, 200, 600, 2000 as buttons (a linear slider hides 16-200),
  costs a unit at 4.7 us (melonDS, chase replay) and adds 13 ms for the rest of the game, labelled as an
  example.

Done when: `py site/make.py build` has no warnings; every node, property and signal named links to its
reference page; the owner has followed sections 2-6 in the editor on the showcase and the look test,
and checked both widgets.

### Guides G-2 to G-4 (added 2026-12-22)

Chosen with the owner (2026-12-22) from architecture.md's feature sections: features with no Godot
equivalent, or one a Godot user would look for in the wrong place. Left out: Timer, keyframes, paths,
2D particles, lists and focus, localization (Godot's own way works, the reference suffices); state
machines (internals/nodes.md has them; S-6's tutorial can use them); testing on the console (overlaps
internals/frame.md, internals/testing.md and onboarding/budget.md; revisit as a narrow "why
does my game drop frames" task only if those leave a gap). Each guide follows G-1's form: one page in
`site/guides/`, the writing rules above, a toctree entry and a line on the front page, widgets only for
consequences and agreed with the owner before building, and links to internals or onboarding pages for
the "why" instead of explaining it again. Each session first writes its page's flow here and gets the
owner's agreement, as G-1 did.

G-2 Conversations. Read: internals/text-and-dialogue.md (the design; the guide links to it) and internals/game-data.md
(the bag, functions ink calls); docs/dialogue-plan.md's Status and Decisions; `templates/dialogue/`; the editor's Story panel.
Covers, in outline: writing an ink story and where it goes; DialogueRunner and the stories the engine
holds; copying a view template (Templates menu) and changing its look (RichTextLabel, NinePatchRect,
ScreenAnchor2D); choices; ink calling game functions and the flags (not ink variables); playing a story
through in the Story panel; what it costs. Wait for familiar's adoption of the views if it is under
way, so the guide shows what a real game did.

G-2's flow, agreed with the owner 2026-12-22. familiar has no dialogue yet (no commits, no `.ink`), so
the worked example is the showcase's `talk` and `talk_box` scenes and `dialogue/talk.ink`. Page
`site/guides/conversations.md`. No widget (a stretched frame or a lost portrait colour shows as a
screenshot); pictures are PC captures of the talk scene and the Story panel, taken by the session.
1. **Where it differs from Godot.** Godot has no dialogue system; people add Dialogic or a Yarn
   plugin. duality adopts ink and splits three ways: the story (ink), a runner that plays it and draws
   nothing, views the game copies in and owns. Links internals/text-and-dialogue.md for the why.
2. **A first story.** `dialogue/NAME.ink` in the game folder; the build runs inklecate and dlstory
   (a bad line stops the build, naming it); lines, `#speaker:` tags, knots, `-> END`. Playing it
   through in the Story panel (double-click in FileSystem): step back, variables, knots.
3. **The runner.** A DialogueRunner with `@story`, `start(knot)`; its signals and `advance()` /
   `choose(i)`; a story stays loaded across scenes, at most `DL_STORIES` at once.
4. **A view from a template.** Templates > dialogue: DialogueBox on the bottom screen, SpeechBubble
   over a 3D speaker (ScreenAnchor2D); a view finds its runner by story name
   (`DialogueRunner::playing`); which lines go where (the speaker tag).
5. **Changing its look.** NinePatchRect frames (edges repeat in 8 to 64 pixel pieces, never
   stretch); RichTextLabel's reveal and markup; markup colours cost bitmap colours
   (`DL_MARKUP_COLORS`); portrait and name plate.
6. **Choices.** `+ [text]`; the box's buttons; `choiceText()` for a view of your own.
7. **The story and the game.** Tags as events (`tagged`); `give_item`, `item_count` and the flag
   functions after `useItemBag` / `useGameFlags`; flags, not ink variables, for what the game reads;
   `getInt`/`setInt` for the rest. No functions of the game's own yet: a tag does that job.
8. **Saving and languages.** `save()` / `restore()`, restore in a scene load; `NAME.fr.ink`,
   `reloadStory()` in `onLanguageChanged`.
9. **What it costs.** ~118 KB of code only when a story is played; file + ~20 KB a loaded story; a
   line up to 3.6 ms on the DSi, spread at most 2 ms a frame; no allocation while playing. Try it:
   the showcase's talk scene and `replays/talk_flags.txt`; one line onward.

G-3 Game data. Read: internals/game-data.md (the design; the guide links to it); `templates/items/`; an
example game's `data/*.json`. Covers, in outline: a table in `data/` and its typed struct in the
generated `tables.h` (Godot readers expect Resources); weighted tables and `Random::game()`; items and
`ItemBag` as one of the tables; `GameFlags` and how flags save; what each costs in ROM and RAM.

Made in G-3 (2026-12-22, owner): the flow above as drafted (eight sections, ending in Try it); no new
widget, since saving rows by hash is chapter 11's `save-versions` lesson, which the page recalls.

G-4 3D art. Read: docs/baked-3d-art.md (the source; written for us, so rewritten for a reader),
examples/hedge_wizard/AGENTS.md, the look test; links to internals/rendering-3d.md. Starts where onboarding/3d.md stops (it covers polygon
budgets and glTF): light baked by Blender scripts, characters, cut-out cards, the sky, collision
meshes, and the pitfalls found. Pictures: real screenshots from melonDS and the editor, no drawn
mock-ups. Its "still to check on the DS" items stay marked as unmeasured.

G-4's flow, drafted 2026-12-22. Decided with the owner (2026-12-22): the wizard as the example, scripts
with one line on hand-made files, no widget. The flow: `site/guides/baked-3d-art.md`, worked example
`examples/hedge_wizard` (measured on the DS in melonDS; the look test is not), the look test named where it
differs (the realistic look).
1. **Where it differs from Godot.** Godot lights at run time (lamps, shadows, global illumination); the
   DS lights vertices from four directional lights, no shadows. So Cycles bakes the light into the
   texture and the DS draws it unlit; the limit becomes texture memory. Baked light doesn't move:
   characters keep run-time light. Picture: the clearing's Cycles render beside the game's capture.
2. **The budget for one area.** The wizard's table (level ~1000 polygons, cards 70, sky 128, wizard 160;
   96 + 96 + 16 + 4 KB in `3DBigTextures`); glTF quads become two polygons; Compressed4x4's slots and
   "3D texture memory full" at load (no build check yet). Links onboarding/3d.md for the 2048.
3. **A level from a script.** Blender run headless, the script and `.glb` committed; copy
   `clearing_blender.py` and the kit; bevels and noise, hidden faces deleted, one object and one
   texture; the UV margin against Compressed4x4 blocks; sharing the texture by what the camera sees;
   `NAME.import.json` (`maxTextureSize`, `format3d`). Hand-made Blender files work the same; one line.
4. **Baking the light.** The bake settings; Standard view and colours at most 0.5, or the sun clips to
   white; one shared `lighting.py`, and the scene's DirectionalLight3D matched to its sun; detail from
   materials (big stepped patches, grass on faces that look up, emission for glows); a second mood from
   the same script.
5. **Collision.** A separate `-colonly` mesh; 48 triangles near one body and the script's check; steps
   as one ramp; no wall at the rim (the SpringArm3D pulls the camera in).
6. **A character.** One bone per part with weight 1; bake only its colour and shade; a lit material
   and a DirectionalLight3D; Palette256 outside slot 0; ShadowVolume3D and the polygon ID; the pose
   contact sheet; the walk played at the speed it moves (`speedScale`).
7. **Grass cards.** Two crossed cards, Palette16 cut-out; light baked into vertex colours; the
   corners that bake black.
8. **The sky.** A dome under Sky3D, not a background layer (why: tiles); the panorama render; the
   half-texel edge and the cone underneath; `"fog": false`.
9. **Checking it.** The script's `_cycles.png`, a PC capture, `build REPLAY=` and the worst second;
   two fires cost 2 ms. What isn't measured yet (Compressed4x4 on hardware, the DSi), marked so. Try
   it: the wizard's replay; one line onward.

No widget proposed: the consequences here (a clipped sun, a black bake, a seam) show best as real
pictures. Pictures: PC captures and Blender's own renders from `examples/hedge_wizard`, one melonDS capture
if the owner wants it.

### O-0 Onboarding plan in detail

Read: this file; `docs/learning/ds-video.html`, `docs/learning/3d.html` (sections on limits), `docs/learning/screen-plan.html`;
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

GitHub Pages, by `.github/workflows/pages.yml`: a push to main that changes the site or the engine's
headers builds the site and publishes it at https://20akshay00.github.io/Duality/. The reference
needs `dldoc` (libclang), so the workflow runs on Windows with MSYS2 and builds it there, as
build.yml does for the plain reference. A docs.json in git, the earlier recommendation, would have
let the site build with only Python, but it is half a megabyte that every `///` edit would have to
remake.

Left to do, once the repo is public: Settings > Pages > Source: GitHub Actions, then Actions >
pages > Run workflow for the first publish; then link the site from the README.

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
