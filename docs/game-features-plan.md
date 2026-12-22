# Features for a wider range of games (plan, 2026-12-17)

The 2D and 3D cores cover most genres. This file lists the general features still missing, each as one
piece of work. Dialogue has its own plan (docs/dialogue-plan.md). Local wireless play is left out for now.

One piece per session. A session reads *Status*, its own piece, and the internals pages the
piece names. At the end it updates *Status* (one line: date, commit), records decisions on
its subsystem's internals page (site/internals/), and waits for the owner's approval to commit. Each piece is a whole feature (engine,
scene file and editor) and follows CLAUDE.md's engine rules: a test for new logic, `///` docs on everything
registered, the layer check, and DS costs measured in melonDS before the piece is called done.

The pieces are independent unless *Depends* says so. Suggested order: F1 and F2 first (small, and F3
uses F2), then F3 (the launcher needs it), then the rest as games need them.

## Status

| Piece | State |
|---|---|
| F1 Timer node | done 2026-12-17, commit "F1: Timer node" (archive/architecture.md, "Timer"); seconds rounded to whole frames; the catcher spawns fruit with one |
| F2 stylus gestures | built 2026-12-18, commit "F2: stylus gestures" (archive/architecture.md, "Stylus gestures"); showcase `skim` scene + replay pass on PC and melonDS (gui pass 23 µs worst second, 0 dropped); thresholds still to check on the DSi |
| F3 scrolling list and D-pad focus | done 2026-12-18, commit "F3: scrolling list and focus neighbours" (archive/architecture.md, "Scrolling lists and focus neighbours"); showcase `shelf` scene + replay pass on PC and melonDS (worst second same as idle); the launcher grid moves onto it in a launcher session |
| F4 paths | done 2026-12-18, commit "F4: paths in 2D and 3D" (archive/architecture.md, "Paths"); Path2D/3D (with `closed`) + PathFollow2D/3D, editor gizmos in both views, platformer bat and cube `rail` scene; sampling 1.7 ms at load (worst 34 ms), following 4 µs a frame |
| F5 2D particles | built 2026-12-19 (archive/architecture.md, "2D particles"); Particles2D with node properties, frames over a life; platformer dust and coin bursts + replay; Inspector Play and a gizmo; 64 particles about 1.25 ms a frame in melonDS (render 1.15 ms); commit "F5: 2D particles", merged 2026-12-19 (b97d0f5) |
| F6 keyframed property animation | done 2026-12-18, commits "F6 part 1: keyframe animations" and "F6 part 2: the editor's Animation panel" (archive/architecture.md, "Keyframe animations"); showcase `curtain` scene + replay; melonDS: about 19 µs a property track a frame |
| F7 rotated collision shapes | done 2026-12-18 (archive/architecture.md, "Phase 13", F7): already built in 13d; added a rotated-rectangle ramp and a spinning bar to the platformer, two tests; 4.2 µs per circle-vs-rotated-rectangle pair in melonDS, but 65 µs per cast overall |
| F8 maps larger than 512x512 | F8a built 2026-12-19, commit "F8a: the hardware map as a ring" (archive/architecture.md, "Phase 13", F8a); showcase `roam` + replay, melonDS: a cell step 133 us + 64 us copy (was 2.6 ms + 0.16 ms); F8b built 2026-12-19, commit "F8b: large maps read from the card in chunks" (archive/architecture.md, "Phase 13", F8b): layers past 64 cells read from `maps/chunks.bin` through a shared cache; showcase `roam` in melonDS: about 0.6 ms a 2 KB chunk, 0 stalls, 0 dropped; DSi not measured |
| F9 localization | done 2026-12-19, commits "F9 part 1: localization in the engine, the build and the showcase" and "F9 part 2: the editor's Strings panel, language picker and key suggestions" (archive/architecture.md, "Localization"); the editor part not yet tried by the owner |
| F10 items | F10a built 2026-12-19 on branch f10-items, not committed (archive/architecture.md, "Items"): `duality/items/`, `ItemBag` in DL_SAVE, items.json run, Project Settings > Items; showcase `satchel` + replay pass on PC; merged 2026-12-19 (bcbb41a). F10b done 2026-12-19, commit "F10b: ink's item functions" (archive/architecture.md, "Items"): ink's item functions, declared by the build, literal names checked, the Story panel's scratch bag; showcase `talk` gives a potion. F10c built 2026-12-21 on branch f10c-inventory (archive/architecture.md, "Items"): `templates/items/` InventoryView, the editor's Templates menu (dialogue views moved there), the `frameSize` import setting; showcase `satchel` (Select) + replay pass on PC and melonDS (worst second: 0 dropped, slowest 7.1 ms, propagate 2.5 ms; not yet traced to opening or the scene start) |
| F11 focus scope, cancel and the state stack | done 2026-12-19, commit "F11: focus scopes" (archive/architecture.md, "Focus scopes"); showcase `camp` + replay pass on PC and melonDS (GUI pass 23 µs worst second) |
| F12 state machine | F12a done 2026-12-21, commit "F12a: state machines" (archive/architecture.md, "State machines"): `core/state_machine.h`; states' methods found by name (`chaseEnter`), the table written by dlscript, misnamed methods reported by the build; the machine as an enum property, dlscript's `DL_ENUM` for script enums; showcase `chase` guards (replay `chase_guards`) and `camp` on a pushdown machine; melonDS process at most 401 µs in the worst second. F12b done 2026-12-21, commit "F12b: the Remote tree and live Inspector" (archive/architecture.md, "The Remote tree"): the Scene panel's Remote tab and a live Inspector during Play on the PC host, over the host's stdin and stdout (`--remote`); checked with a scripted run of `chase` (tree, `brain: Chase`, an edit set, a bad one refused); the owner tried it in the editor |
| F13 coroutines | done 2026-12-21, commit "F13: coroutines" (archive/architecture.md, "Coroutines"); showcase `duel` + replay pass on PC and melonDS (tweens + coroutines 7 µs worst second, 0 dropped); DS frames 56-88 bytes |
| F14 data tables and weighted random tables | designed 2026-12-21 (see F14). F14a built 2026-12-21 on branch f14-data-tables (worktree ../duality-f14), commit "F14a: data tables" (archive/architecture.md, "Data tables"): data/NAME.json -> tables.h by dltables, items moved to data/items.json, Project Settings > Data; showcase `satchel` reads `tables::items::potion.heal`, its replays pass on PC; ROM builds; the Data tab not yet tried by the owner. F14b built 2026-12-21 on branch f14b-weighted-tables (worktree ../duality-f14): `weighted TABLE` columns (`WeightedRows<Row>::pick()`), `Random::game()` (not `random::game()`: POSIX's `random()` clashes), seeded from the clock except in replays; the editor's Data tab types and shows them; showcase `encounter` with replays/encounter_steps.txt |
| F15 game flags | done 2026-12-21, commit "F15: game flags", merged (62e6df2) (archive/architecture.md, "Game flags"): `duality/flags/`, data/flags.json as a data table with a `start` column, `GameFlags<N>` in DL_SAVE, ink's `get_flag` / `set_flag` / `add_flag` on the flags named by `DialogueRunner::useGameFlags`, the Story panel's scratch flags; showcase `talk` + `replays/talk_flags.txt` pass on PC; not run on the DS; the editor part not yet tried by the owner |
| F16 message log | built 2026-12-21 on branch f16-message-log, commit "F16: message log" (archive/architecture.md, "Message log"): `MessageLog` over its Label children, Wait and Auto modes, `idle` for coroutines; `templates/messages/` (Templates > Messages); showcase `duel` instances it, hero turns Wait and slime turns Auto; replay passes on PC and melonDS (worst second 0 dropped, process 33 µs); the template not yet tried by the owner in the editor |

## F1 Timer node

- Gap: a delay or a repeating event needs a tween (`tweenInterval` + `tweenCallback`) or a counter.
  Godot games use a `Timer` node, set up in the scene file.
- Build: `Timer` with `waitTime`, `oneShot`, `autostart`, a `timeout` signal, `start()`, `stop()`,
  `timeLeft`. It stops while the tree is paused.
- Decided: `waitTime` in seconds (`fx12`), as `AnimationPlayer` and `NavigationAgent2D`, counted as whole
  frames.
- Done when: tests cover one-shot, repeating and paused timers, and an example uses the node.

## F2 Stylus gestures

- Gap: `input::touch()` gives the position, down and released. Every game that wants a tap, a drag
  or a swipe works it out itself. The DS touch screen reads one point and jitters by a few pixels.
- Build: tap, double tap, long press, drag (start, offset, end) and flick (speed on release), worked out
  once a frame from the touch state, with a dead zone for jitter. Controls receive them through
  `gui_input`.
- Decided (2026-12-17): the recognizer lives in `core/input` (`input::gestures()`, one flags-and-data
  value per frame, usable without a Control); `GuiInput` passes it to the control first touched, also
  after a drag leaves its box, as a `guiInput` signal. Thresholds: project defaults in input.json (the
  editor's project settings) and `input::setGestureSettings()`; times in seconds (`fx12`) counted as
  whole frames, as F1. Every tap fires on release; the second of a double tap also sets `doubleTap`.
  Replay scripts gain `touch X Y -> X Y` (a straight drag across the line's frames). Starting
  thresholds, to check on the DSi: dead zone 4 px, tap 0.25 s, double tap 0.3 s and 16 px, long press
  0.5 s, flick 240 px/s over the last 4 frames.
- Done when: replay scripts with stylus input check each gesture in the PC host; the thresholds are
  checked on the DSi.

## F3 Scrolling list and D-pad focus

- Gap: a list longer than the screen (inventory, shop, save slots, the launcher's library) has no
  container, and nothing moves focus between Controls with the D-pad.
- Build: `ScrollContainer` (hides and clips what is outside its rectangle, scrolls to keep the focused
  child in view, drag-scroll from F2) and focus on `Control`: one focused Control, D-pad neighbours
  (worked out from position, or set by hand), a focused look, `focusEntered` / `focusExited` signals.
- Found: D-pad focus already exists (`Control`, 8e: one focus, nearest neighbour, signals, a "Focus"
  child as the focused look). F3 adds hand-set neighbours, the scroll container and a grid.
- Decided (2026-12-18): clipping hides whole items. An item only partly inside the box is not drawn
  and takes no touches, but the D-pad can still reach it, and focusing it scrolls it into view. A
  hardware window was rejected: it clips by screen area, so it would also hide every other Label and
  sprite outside the box, and transitions take the windows. No `ItemList`: the content is a
  `VBoxContainer` or a new `GridContainer`. `ScrollContainer` has an optional page snap so the
  launcher's 4x3 grid can move onto it, in a later launcher session (not in F3).
- Build: `Container` base (layout on demand, shared by the boxes and the grid); `GridContainer`
  (`columns`); `ScrollContainer` (one content child, whose child controls are the items; vertical
  or horizontal; follows the focus; drag and flick from F2, a drag that starts on an item cancels its
  press; page snap); `Control::focusNeighbourLeft/Up/Right/Down`.
- Done when: the launcher's library picker can use it; tests cover focus moves and scrolling into view.

## F4 Paths

- Gap: patrol routes, rail movement and shoot-'em-up attack patterns need a curve to follow. Nothing in
  the engine stores one.
- Build: `Path2D` (a curve drawn in the editor) and `PathFollow2D` (moves its children along the curve
  by distance, with `progress`, `loop` and `rotates`). The curve is sampled into points spaced by
  distance, so following it is a table lookup.
- Decided 2026-12-18: cubic Bezier segments (each point with in and out handles). `Path3D` and
  `PathFollow3D` come in the same piece, sharing the sampling code; in 3D, `rotates` needs an up vector
  to turn the curve's direction into a full orientation. The scene file keeps only the points and
  handles (a property holds at most 255 bytes, too few for a sampled table); the DS samples the curve
  when the path enters the tree, which also lets scripts build paths.
- Done when: an enemy patrols a path in a 2D and a 3D example; the editor draws and edits the curve's
  points and handles in both the 2D and 3D views.

## F5 2D particles

- Gap: only `Particles3D` exists. A 2D game has no node for dust, sparks or explosions.
- Build: `Particles2D` drawing hardware sprites: amount, lifetime, speed and spread, gravity, frames of an
  `AnimatedSprite2D`-style strip, one-shot or continuous.
- Cost: each particle is one of the 128 sprites a screen can show, shared with the game's own sprites
  (archive/architecture.md, the sprite limits). The node needs a cap and a clear warning.
- Done when: an example shows an explosion and a dust trail; the cost of 64 particles is measured in
  melonDS.

## F6 Keyframed property animation

- Gap: `AnimationPlayer` plays skeletons only. A cutscene, a title intro or a door with several moving
  parts is written as tweens in code, and the editor cannot show it.
- Decide first: whether to build it at all. Tweens cover the behaviour; the gain is an editor timeline
  that previews and edits the sequence without a rebuild. If yes: tracks on any registered property
  (values, method calls, sounds), an animation file format, and a timeline panel in the editor.
- Decided (2026-12-18): build it. `AnimationPlayer` plays it; animations in their own files
  (`animations/NAME.anim.json`); value and method tracks (a sound is a method key); a full editor timeline.
  Two sessions: part 1 engine + format + converter, part 2 the editor.
- Part 2: the Animation panel (tracks and keys, scrub previews the scene, a key from the Inspector's value,
  drag / delete keys, curve per key, add / remove tracks); the editor's runtime twin of the converter; the
  scene run's check that a player's `library` exists; an example cutscene; the per-track cost in melonDS.
- Done when: a short cutscene in an example plays from an animation file and can be scrubbed in the editor.

## F7 Rotated collision shapes

- Gap (as first written; in fact 13d had built it, see *Status*): 2D collision shapes are axis-aligned
  (archive/architecture.md, "Phase 12: physics bodies"). Slopes, rotated platforms and spinning hazards cannot collide.
- Build: rotated rectangles tested with separating axes (4 axes, a few dozen fixed-point multiplies),
  and `CharacterBody2D` sliding along them, slopes included.
- Done when: tests cover overlap and sliding; a character walks up a slope in an example; the cost per
  pair is measured.

## F8 Maps larger than 512x512

- Gap: a background map is at most 512x512 pixels (archive/architecture.md, "Phase 6", "Later", and the
  roadmap row "Large maps"). Overworlds, metroidvanias and long levels need more.
- Build: the full map in RAM (or in chunks on the card), and the hardware map as a ring buffer: when the
  camera crosses a tile row or column, the new row or column is copied in during the vertical blank.
  Tile-map collision reads the full map.
- Decide: largest size and where the map lives (a 256x256-tile map is 128 KB of RAM); chunks from the
  card or the whole map loaded at once.
- Done when: a 2048x2048 map scrolls in every direction in melonDS without a torn row; the copy time
  per frame is measured.
- Found (2026-12-19): any size already scrolls. The renderer refills a 33x25-cell window whenever the
  camera crosses a cell, and VBlank copies its 25 rows. Showcase `roam` (128x128 tiles of 16 px,
  `make_roam_map.py`, replay `roam_all_ways.txt`), melonDS: refill up to 4.27 ms, copy up to 1.26 ms,
  638 refills in 970 moving frames, no torn row. That is a quarter of a frame per layer per screen.
- Decided with the owner (2026-12-19), in two parts:
  - **F8a ring buffer.** An unturned map layer keeps the 64x64 hardware map as a ring (wrapping on): a
    cell step writes only the new row or column. Turned or scaled layers keep the full refill.
  - **F8b chunks from the card.** A map layer larger than 64x64 tiles streams from the ROM's files in
    chunks of 32x32 tiles (2 KB); smaller ones stay compiled in. `maps/NAME.import.json` `"stream"`
    overrides, as for recorded music. A shared cache of 32 chunks (64 KB, settable in project.json),
    filled in the main loop ahead of the camera. A read of a chunk not loaded (collision or code far
    from the camera) loads it at once; the resource monitor counts these stalls.

## F9 Localization

- Gap: every string is written into scenes and code in one language.
- Build: a string table per language (one file the build converts for the ROM); `Label` text given as a
  key; the language taken from the console's firmware setting, changeable by the game. For dialogue,
  one ink story per language, chosen the same way.
- Depends: dialogue D3 for the ink half. Accented Latin letters need the fonts to have them; scripts
  beyond Latin (Japanese) are the separate Unicode item in docs/2d-todo.md.
- Decide: the table format; how the editor shows and edits keys.
- Done when: an example switches between two languages, menus and one dialogue both.
- Decided (owner, 2026-12-18):
  - **One CSV**, `strings.csv` in the game folder: a `key` column, then one column per language
    (`en`, `fr`, ...; the first is the default). The build writes one file per language into the ROM's
    files; only the current language is in RAM.
  - **A Label's text is the key** (Godot's way): text matching a key shows that key's translation and
    follows language changes; `autoTranslate` turns this off per label. Code calls `tr("KEY")`.
  - **Latin-1 on the DS**: the build turns UTF-8 into one byte per character (0xA0-0xFF), so layout,
    lengths and the reveal don't change. Japanese stays the Unicode item in docs/2d-todo.md.
  - **Accents overhang the line**: line heights stay as they are (ark12 14 px); a label's tile strip
    grows when a glyph reaches above or below its line.
  - **Editor**: a Strings panel (keys by languages, add / rename / remove, missing cells marked), a
    language picker for the canvas preview, key suggestions in the inspector's text field.
  - Stories: `dialogue/NAME.fr.ink` beside `NAME.ink`; a runner naming `NAME` gets the current
    language's story when there is one.
- Parts: 1 engine, build and example; 2 the editor.
- Decided for part 2 (owner, 2026-12-19):
  - The Strings panel is a dock tab beside Story: double-click strings.csv or View > Strings; without a
    strings.csv, a button makes one (`key,en`).
  - Cells edit inline on one line; the selected row also gets a multi-line box below the grid. The
    panel's own Ctrl+Z while it has focus; saved on Ctrl+S, Play and close, as the Story panel.
  - Renaming a key rewrites every Label in the game's scenes whose text is the old key (the open scene
    through an undoable command); the Output lists the scenes changed and `tr("OLD")` calls in
    source/, which are never edited.
  - The canvas preview gets its string files built in memory from strings.csv, served through the
    preview's `openRomFile`, so the engine's own `translation::` runs there.

## F10 Items

- Gap: every game with items writes the same bookkeeping: a list of item kinds, how many of each the
  player holds, saving that, and dialogue asking "has the key?". The rules on top (slots, weight, grids,
  equipment, crafting, shops) differ by genre and stay in the game.
- Shape: data, not nodes. An item table (`items.json` -> generated C++), and `ItemBag<N>`, a fixed array
  of (item, count) that a `DL_SAVE` struct holds as a member. Views are the game's, built from F3's lists.
- Decided (2026-12-19): an item is saved by the hash of its name, not its place in the table, so
  reordering, adding or removing items keeps saves; the build refuses two names with the same hash.
  Per item: `name`, `description`, `icon` (a frame number in the game's icon sheet, so the table needs no
  art pipeline), `max` (the most one bag holds; none = no limit), `tags`, and `data` (named whole numbers:
  price, heal, damage) as the open end for genre rules. `name` and `description` may be strings.csv keys (F9): a view shows them through `tr()` or a Label.
  The bag keeps a change counter (not saved) for views to redraw on; no signals, since it isn't a node.
- F10a: `duality/items/` (table lookup, `ItemBag`), `DL_SAVE` accepting a bag, `items.json` converter in
  dlscene and the build, the editor's Project Settings > Items tab, tests, a showcase scene.
- F10b: ink functions `has_item`, `item_count`, `give_item`, `take_item` bound by DialogueRunner to a bag
  the game names; the Story panel's play-through gets a scratch bag; the build checks item names in ink.
  Depends: F10a, dialogue D3.
- F10c: an inventory view template (Templates > Items > Inventory): a grid on F3's list with icon, count
  and description, D-pad and stylus. Depends: F10a.
- Done when: the showcase keeps a bag across a save and reload, an ink line gives an item, and the
  template shows it.

## F11 Focus scope, cancel and the state stack

- Gap: nested menus (an RPG's command window over its party window) leak focus. Nearest-neighbour focus
  searches the whole tree, so the D-pad can walk into a visible parent menu, and nothing backs out one
  level on `ui_cancel`.
- Build: a focus scope on a Container (focus stays inside it while it is the top scope), `ui_cancel`
  closing the top scope and returning focus to the control that opened it. Designed together with F12's
  pushdown stack, so a menu screen can be a pushed state.
- Done when: a showcase scene opens a submenu over a visible menu, the D-pad stays inside it, and cancel
  returns to the exact entry that opened it; tests cover scope push and pop.

## F12 State machine

- Gap: player control, enemy AI, menu flow and battle phases each hand-roll a switch on an enum.
- Shape: a plain C++ helper a script owns, not a node per state. An enum of states, `enter` / `exit` /
  `process` per state, changes deferred to a safe point in the frame, fixed size, no heap. A pushdown
  variant keeps a small fixed stack (pause over play, submenu over menu). Depends: F11 (shared design).
- Decided (2026-12-19): each state's code is a table of the owner's methods, one line a state
  (`{EnemyState::Chase, &Enemy::chaseEnter, &Enemy::chaseProcess, &Enemy::chaseExit}`, nullptr for a
  part a state lacks), a static constexpr table the machine points to. Changes (`change`, `push`,
  `pop`) wait for the machine's `process()`, which applies them before and after the state's process.
  Pushing doesn't exit the state below; popping doesn't re-enter it. Menus join F11's scopes by
  convention (archive/architecture.md, "Focus scopes").
- F12a: the machine (fixed size, no heap); a machine member is an enum property (the scene file and
  Inspector pick the starting state; `--print Node:brain` reads the current one); dlscript registers an
  enum declared in a script (`DL_ENUM` written for it), so state names need no hand-written list.
  Showcase: an enemy, and `camp`'s windows moved onto a pushdown machine.
- F12b (owner's choice, 2026-12-19, over logging state changes): a live Inspector during Play on the
  PC host. The editor asks the running game for the selected node's values and shows them, for every
  property, not only states. A link from the PC host back to the editor; melonDS and the DSi stay
  without it.
- F12b scope (owner, 2026-12-21: "like Godot's Remote tab"): during Play the Scene panel also shows
  the running game's tree (nodes made at run time included), and the Inspector edits live values
  through the registry's setters; edits vanish when Play stops, as in Godot. Later, separate
  pieces if wanted: the DSi over the Wi-Fi debug link; first a test of whether that link works
  through melonDS's emulated Wi-Fi.
- Done when: a showcase enemy and a menu flow use it; tests cover deferred changes and the stack; the
  Inspector shows the enemy's state change during Play.

## F13 Coroutines (was: sequencer)

- Gap: a battle turn or a cutscene ("attack, wait, flash, number pops, next turn") is a chain of signal
  callbacks, split wherever a wait's length depends on gameplay, with connections to undo and flags
  polled in `process()`.
- Decided (owner, 2026-12-21): C++20 coroutines, Godot's `await`, not a sequencer class or new tween
  steps. A node's member function returning `Coroutine` can `co_await` any signal (its value comes
  back), another coroutine, `waitFrames(n)`, `waitSeconds(s)` and `waitUntil(condition)`. Tweens stay
  for animating values (`co_await tween.finished`); F6 keyframes for fixed timing.
- Build: frames from a fixed pool (`DL_COROUTINES` of `DL_COROUTINE_FRAME_BYTES`; too big or too many
  panics, naming the size needed); a coroutine stops when its node leaves the tree, as tweens do; a
  signal wait is a one-shot connection that ends itself. Editor: the two engine limits in Project
  Settings, and the resource monitor's pool use and largest frame.
- Measure first in melonDS: a realistic turn's frame size, and a suspend + resume's cost.
- Done when: a showcase battle turn is one coroutine; tests cover each kind of wait, cancellation and
  a full pool.

## F14 Data tables and weighted random tables

- Gap: monsters, skills, classes and level curves are hand-written C++ arrays. F10's items.json is the
  right shape for one kind of data only.
- Build: F10's table generalised to named tables (json -> generated C++, editor tab, open `data`
  fields), items becoming one such table. Weighted random tables (encounters, loot, AI choices) in
  fixed point over a seeded generator, so replays stay deterministic. Depends: F10a.
- Done when: the showcase draws an encounter from a table, the same in a replay each run.
- Decided with the owner (2026-12-21):
  - A table is `data/NAME.json`: `"columns"` (name -> type: `int`, `fx`, `bool`, `text`, `tags`,
    `ref TABLE`; F14b adds `weighted TABLE`) and `"rows"` (id -> cells; a missing cell is 0, "", false,
    none). The build writes one `build/tables.h` (a typed `Row` struct per table) and `tables.cpp`;
    scripts `#include "tables.h"`. Rows are named constants (`tables::monsters::slime.hp`: a misspelled
    column or row fails to compile), with `find(id)`, `find(hash)` (saves), `count()`, `at(i)`. Ids hash
    as items' do, checked alike.
  - Items move to `data/items.json`, a table like any other: its `name`, `description`, `icon`, `max`
    and `tags` columns fill the `ItemDef`s bags and ink use; other columns replace items' `data`
    values (`tables::items::potion.heal`).
  - Weighted tables (F14b): a `weighted TABLE` column holds `[[row, weight], ...]` pairs, whole-number
    weights, `""` for nothing; `.pick()` returns a row pointer or nullptr. They draw from
    `random::game()`, an engine-held `Random` seeded from the clock, fixed in replays (PC `--input`,
    DS `REPLAY=`), or from a `Random` the game passes.
  - Two sessions: F14a tables, items moved, the editor's Data tab; F14b weighted columns,
    `random::game()`, the showcase encounter and replay.

## F15 Game flags

- Gap: progress flags ("boss beaten", "talked to the smith") end up split between ink variables and the
  save struct. Flags are stored state read later, unlike signals, which are events gone once delivered.
- Build: one saved table of named flags and counters (named in a json, saved by name hash like F10's
  items), read and written from C++ and ink. Depends: dialogue D3.
- Done when: an ink line sets a flag, C++ reads it after a save and reload.

## F16 Message log

- Gap: "Slime takes 12 damage" lines one after another, waiting for a button or advancing on their own,
  are written again by every RPG, roguelike and tactics game.
- Build: a text queue node over a Label (fixed line count, wait or auto-advance, `tr()` keys from F9),
  with a view template like F10c's.
- Decided (2026-12-21): the log's lines are its `Label` children, top to bottom (styled in the scene).
  `post()` formats at once (`tr()` + printf; a plain key stays a key, so its Label follows a language
  change). Lines appear one at a time and older ones scroll up: in Wait mode each waits for an action
  (`waiting` signal, for a prompt), in Auto mode each holds `lineSeconds`; `idle` fires when the queue
  empties (`co_await log->idle`). A fixed queue of 16 pending lines; overflow panics, naming the log.
- Done when: a showcase battle reports through it with both advance modes.
