# The docs overhaul plan (agreed 2026-12-24)

The docs site (site/) covers most of the engine, but a newcomer can't tell where to start, nearly
every page leans on Godot, and pages for users and for engine developers share one flat menu. This
plan regroups the menu, rewrites pages for a reader who knows neither Godot nor the DS, and gives the
site more pictures. docs/docs-site-plan.md still holds how the site is built, its commands and its
earlier decisions. Where the two disagree, this file wins.

**One piece per session.** Read *Status*, *Decisions*, *Rules for every page* and your piece, and only
the files the piece names. At the end, update *Status* (one line: date, commit, pending checks) and
wait for the owner's approval to commit.

## Status

| Piece | State |
|---|---|
| V-1 menu, home page, writing rules, VRAM chapter as the sample | done 2026-12-24, 36f95b14; owner approved the direction. The other pages still open with Godot (V-3) |
| V-1b widget audit (added by the owner) | done 2026-12-24, 39b496f5: 32 widgets, 20 kept, 10 removed, 2 turned into drawings |
| V-2 Install, Key concepts, Your first scene, Coming from Godot | done 2026-12-24, 54709bcb. Install links to the GitHub releases page, unchecked: before publishing, see that a full zip is there. Owner to follow Your first scene in the editor |
| V-3a course chapters | the course's index and chapters 1, 2, 4 done 2026-12-24, d2f1fe5e (3 was V-1's sample); 5, 6, 7 done, 994b7384; 8 to 11 done: the course is finished. DSi measurements for 5 and 8 pending |
| Falling Catch's new look (added by the owner) | done 2026-12-24: a dragon's hoard and a mine cart instead of the orchard and basket. Art rendered in Blender by `tutorials/falling_catch/make_art.py`; nodes, scenes, scripts and art files renamed (Cart, Treasure, Fireball, Cavern, Mine), sprites bigger; the Labels use the Alagard font from the project's `fonts/` (one more setting, agreed with the owner); the names and numbers updated in site/tutorial and Key concepts, the prose otherwise untouched (V-3b). Owner to look at it on a DS |
| Falling Catch's second look (asked for by the owner) | done 2026-12-28 on branch cat-shelf: a cat pushing crockery off a shelf and a mouse with a cushion, instead of the dragon and the cart. The owner found the dragon close to shovelware and wanted the top screen to take part. Flat shapes in one palette, drawn by `tutorials/falling_catch/draw_art.py`; the Alagard font is gone. New chapter `site/tutorial/cat.md`. The pages' code blocks were put together chapter by chapter, built and replayed on the PC host. Owner to follow it in the editor |
| V-3b tutorials and existing guides | done 2026-12-27: both tutorials and the 5 guides (menus.md came with E3). Tutorial code compared line by line with the finished games. Owner to read them and follow one tutorial in the editor |
| V-3c feature list and internals | done 2026-12-27: Godot stays in the internals only where a decision compares with it. What a game author needs (column types, signals, defaults, costs) is in the guides, and the internals link there. The internals' index is grouped by subject. Owner to look at the index |
| V-4 styling and pictures | done 2026-12-27: one frame for every picture of a game (`.ds-screens`, owner approved the look), and new pictures on 9 pages, the lit garden in chapter 7 among them. Code captions and sidebar headings needed no change. Open: the owner's editor screenshots, listed under V-4 |
| V-5a menus and touch | done 2026-12-27 (site/guides/menus-and-touch.md); its first menu was run on the PC host as written. Owner to read it and build that menu in the editor |
| V-5b timing and animation | done 2026-12-27 (site/guides/timing.md); its own code samples were compiled and run on the PC host. Owner to read it and make a keyframe animation in the editor |
| V-5c sound, V-5d saving | done 2026-12-27 (site/guides/sound.md, saving.md); their code samples were compiled and run on the PC host, an old save loaded into a changed struct among them. Owner to read them and make a chip sound in the editor |

V-1 to V-5 were merged into main on 2026-12-27. The next pieces start from main. Nothing is pushed without the
owner's word.

## What was found (2026-12-24)

- The Godot habit comes from docs-site-plan.md's own *Writing rules*: "The reader knows Godot" and
  "Open from what the reader already knows (Godot)". 10 of the 11 course chapters and all 4 guides open
  with Godot, and so do two chapters of the first tutorial.
- The menu is a flat list of 11 entries. "Falling Catch" doesn't say it is a tutorial, and the internals
  sit beside the tutorials.
- Timers, coroutines, state machines, controls, lists and gestures are explained only in the internals.
  Game data, dialogue and navigation have a guide and an internals page.
- No page explains nodes, scenes, scripts and signals to someone who has not met them.
- Getting started describes setting up a toolchain and building the editor from source. The README's
  easiest route, a release's full zip, isn't mentioned.
- The home page is a list of nine bullets without a picture.

The overlaps were judged from page headings. The pages were not compared line by line; V-3c does that.

## Decisions

Made by the owner (2026-12-24):
- **The reader knows neither Godot nor the DS.** They have programmed a little. Pages explain C++ that
  a beginner would trip over, and don't teach the language.
- **Internals stay on this site**, in a Contributing group at the bottom of the menu, so links and
  search keep working.
- **The six groups** below.

- **A widget stays only if it teaches something hard to grasp without it** (V-1b): operating it must show a
  result that a sentence, a table or a still picture wouldn't. Calculators, lookups, and a second widget for a
  lesson an earlier chapter's widget taught don't qualify. New widgets pass the same test.

Made while writing the plan (the owner can overrule them):
- **The menu changes, the files stay.** About 40 files outside site/ name pages by path (engine headers,
  example READMEs, CLAUDE.md files, an editor error message). The groups are captions over several
  `toctree` blocks in site/index.md, which Furo shows as headings in the sidebar.
- **Furo, IBM Plex, the logo and the pink and cyan stay.** They match the editor.
- **Node names stay as they are.** `Node2D` and `Sprite2D` are the engine's API.

## The menu

| Group | Entry | File |
|---|---|---|
| Get started | What duality can do | features.md |
| | Install | getting-started/install.md (new, from index.md) |
| | Key concepts | getting-started/key-concepts.md (new) |
| | Your first scene | getting-started/index.md (keeps its path: the editor's error names it) |
| | Coming from Godot | getting-started/from-godot.md (new) |
| Tutorials | Your first 2D game: Falling Catch | tutorial/index.md |
| | Your first 3D game: Lantern Courtyard | tutorial-3d/index.md |
| Guides | Enemies that find their way | guides/navigation.md |
| | Monsters, items and flags | guides/game-data.md |
| | Conversations | guides/conversations.md |
| | 3D art that looks good on a DS | guides/baked-3d-art.md |
| | the new guides, as V-5 writes them | guides/ |
| How the DS works | The DS course, an entry that opens to the 11 numbered chapters; then Numbers and sources and the Glossary | onboarding/ |
| Reference | generated, unchanged | reference/ |
| Contributing | Internals, The widget kit | internals/, widget-kit.md |

Each kind of page answers one question, and links to the others instead of repeating them:

| Page | Question |
|---|---|
| Tutorial | How do I make a whole game, step by step? |
| Guide | How do I do this one task? |
| Course chapter | How does the hardware work, and what does that cost me? |
| Reference | What does this property or function do? |
| Internals | How is the engine built, and why? |

## Rules for every page

These replace the Godot-related lines of docs-site-plan.md's *Writing rules*. The rest of those rules
(tone, sentence rhythm, widgets, numbers with sources) and docs/writing-guide.md still hold.

- **Where Godot may appear:** one line on the home page, the page Coming from Godot, and an internals
  page where it explains a decision. The credits a licence or CREDITS.md requires stay.
- **Openings start from the game or the problem.** The VRAM chapter could open with "Every picture on
  the DS's two screens has to fit in 656 KB of memory."
- **A comparison needs a reason.** Where a chapter compared the DS with Godot to make a point, compare
  it with a PC or a phone, or drop the comparison and state the fact.
- **Duality's own words are explained at first use** on a page or linked to Key concepts: node, scene,
  signal, script, Inspector.
- **Tutorials and guides go step by step:** what to do, a screenshot when the step is in the editor, the
  code, then why it works. Every code block names its file.
- **A picture of a game** is a PC host capture put through `site/frame_screens.py`, with the class
  `{.ds-screens}`. It shows the game at the page's own stage: a tutorial chapter doesn't show what a later one
  adds. Set `DUALITY_SAVE_DIR` for the capture, or a replay writes into the owner's saves.
- **Course chapters keep the casual voice and the widgets.** They get a number in the title and a link
  to their example project under it.

## Pieces

### V-1 The menu, the home page, the rules and a sample chapter

Read: site/index.md, site/onboarding/index.md, site/onboarding/vram.md, site/conf.py.

1. docs-site-plan.md, *Writing rules*: replace the Godot lines with a pointer to the rules above. Do the
   same in docs/onboarding-outline.md if its chapter outlines ask for Godot openings.
2. site/index.md: the six captioned `toctree` blocks. The entries V-2 and V-5 write are added by them.
3. The home page: one paragraph on what duality is, with its one Godot line; a two-screen screenshot of
   a real game; three starting points (make a game, learn how the DS works, look something up); one line
   for contributors.
4. site/widget-kit.md joins the menu (it is an orphan page now).
5. site/onboarding/vram.md rewritten to the rules, as the sample for the other chapters.

Done when: the site builds without new warnings, every page is in the menu once, and the owner has
looked at the home page and the VRAM chapter in light and dark.

### V-1b The widget audit

| Verdict | Widgets | Why |
|---|---|---|
| Kept: a picture goes wrong the way it would on the DS | rotation-settings, line-budget, layer-order, translucency, polygon-budget, line-cache, colour-depth, door-too-narrow | the failure has to be seen |
| Kept: something that happens over time | frame-time, capture-frames, line-effects, sound-channels, ten-enemies, heap-vs-pool, sprite-memory | order and timing decide the result |
| Kept: a mechanism the reader works | vram-banks, tile-map, bg-scroll, palette-recolour, chip-sounds | the rules, or the sound, come from trying |
| Now a drawing | ds-schematic, two-engines | the picture taught; the clicking repeated the text |
| Replaced by a table or a worked figure | memory-speed, fixed-point, bg-memory, music-memory, save-versions | calculators and lookups |
| Replaced by prose | palette-slots, cave-windows, touch-calibration, unaligned-load | one fact, stated in a sentence or two |
| Replaced by prose | texture-memory | sprite-memory's lesson again, and vram-banks shows the slots |

For V-4: a still of `examples/course/07-layers` where cave-windows was, since a lit cave is worth seeing.

### V-2 Get started

Read: site/getting-started/index.md, README.md (Getting started), site/internals/releases.md (its first
two sections), site/internals/nodes.md.

- **Install:** the full zip first, per system. A toolchain of your own comes after it, for people who
  want one. Check that a release with full zips can be downloaded when the page is written; until then
  the page says so.
- **Key concepts:** short, one picture per idea: nodes, the scene tree, scenes, scripts, signals, and the
  two screens (each has its own tree). Drawn from the first tutorial's game.
- **Your first scene:** the rest of today's page, with editor screenshots.
- **Coming from Godot:** what is the same, then a table of differences (no `delta`, `fx12` for `float`,
  C++ scripts, a scene per screen, `const SceneData *` for `PackedScene`, tints that cost palettes). It
  collects the useful comparisons V-3 removes from other pages.

### V-3 Rewriting the existing pages

- **V-3a, the course:** the other 10 chapters and site/onboarding/index.md, a few chapters a session. Check
  each chapter's facts about duality against the engine: vram.md knew four of its eight recipes, and 3d.md
  still says 3D on both screens isn't built (the `3DDual` recipe is). The
  `translucency` widget offers "the DS" or "Godot"; its second choice becomes "true transparency" or
  similar, and layers.md follows.
- **V-3b, tutorials and the 4 guides:** openings, asides, and a file name on every code block.
- **V-3c, features.md and internals:** features.md loses its Godot line. Internals keep Godot where a
  decision refers to it and lose the "as in Godot" asides. Compare each guide with its internals page
  (game data, dialogue, navigation) and keep each fact in one of them. Internals' index stops saying
  "Planned pages".

Done when: `git grep -il godot -- "site/*.md"` lists only the home page, Coming from Godot, internals pages
where a decision needs it, and any credit that must stay.

### V-4 Styling and pictures

Read: site/_static/site.css, site/conf.py, site/_static/widgets/kit.css.

- A caption on code blocks for the file name (Sphinx's `:caption:`).
- One frame for two-screen screenshots, used on every page that shows a game.
- Group captions in the sidebar that read as headings.
- A picture or widget where a long page has none. Screens come from the PC host's `--capture`. Editor
  screenshots are listed for the owner, because the editor can't capture itself.

Agree each visible choice in words first, then show it on one page before applying it everywhere.

Editor screenshots wanted from the owner:

- guides/navigation.md: the showcase's `chase` scene with the region selected and a test path drawn
- guides/navigation.md: the look test's `play` scene with the region's coloured cells in the 3D view
- guides/conversations.md: the Story panel with `talk.ink` open and a play-through running
- tutorial/falling.md: the Signals tab while `timeout` is being connected
- tutorial-3d/lanterns.md: the wisp's path and its handles in the 3D view

### V-5 New guides

One per session, each with an example the reader can open. Check features.md and the reference first,
since the engine-pieces plan (docs/engine-pieces-plan.md) may have added to the topic.

- **V-5a Menus and touch:** controls, focus, lists, gestures (from internals/gui-and-input.md).
- **V-5b Timing and animation:** tweens, timers, keyframes, coroutines, state machines (from
  internals/gameplay-helpers.md).
- **V-5c Sound:** effects, music, volumes, positional sound (from internals/sound.md and the course's
  sound chapter).
- **V-5d Saving a game:** save data, versions, failures (from the course's input chapter and
  internals/game-data.md).

## Checks

- `py site/make.py build` at the end of a piece: no new warnings, no broken links.
- Look at each changed page in light, dark, and a narrow window.
- Engine tests aren't needed for pages. A piece that changes an example or a widget runs that one.

## Other sessions

Engine sessions add lines to site/features.md and site/internals/ while this runs. Merge `main` into
this branch at the start of each piece, and keep V-3c short so it doesn't sit unmerged.
