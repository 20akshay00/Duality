# duality

A small, Godot-shaped 2D and 3D engine for the Nintendo DS (node tree, scenes, `ready()` / `process()`), with a
Dear ImGui editor. These notes are for anyone changing the engine, a person or a coding agent. Build in small,
runnable steps, and put a real design decision to the maintainer with a recommendation before building on it.

**To make a game with duality, don't work in this folder.** Run
`build/editor/duality-editor --new-game FOLDER "Game title" --agent-notes`: it opens no window, makes the game
in a folder of its own inside FOLDER and prints its path. Then follow the `AGENTS.md` in that folder. In a
clone without a built editor, `tools\editor.cmd` takes the same arguments and builds it first.

**site/internals/** holds the design as it stands, one page per subsystem with its decisions
(`site/internals/index.md` lists them; `decisions.md` has the cross-cutting ones). Read the subsystem's page
before changing a design, and update it in the same change, following docs/writing-guide.md. The roadmap is
docs/roadmap.md. docs/archive/architecture.md is the old design record, archived 2026-12-22 and not kept
current: grep it only for how a decision was reached. The build log of phases 2 to 19, with their
decisions, is docs/learning/phase-log.md: grep it for a phase or a name you build on. Most
subsystems also have a study walkthrough in `docs/learning/` (named below); these are learning notes,
not kept in sync, so check them against the code.

The work is split into plans, one piece per session: read the plan's *Status*, *Decisions* and your piece
only, and update *Status* at the end.
- docs/game-features-plan.md: features for more genres (timer, gestures, lists, paths, 2D particles, large
  maps, localization, items).
- docs/engine-pieces-plan.md: what games still need (pausing, panning, platforms, pushing, editable maps,
  labels, DSi cameras, editor conveniences, art per scene, Unicode).
- docs/dialogue-plan.md: conversations (ink stories, DialogueRunner, view templates, the editor's Story tab).
- docs/console-plan.md: idle frames, the DSi power button, wireless play.
- docs/engine-gaps-plan.md: engine gaps found building the 3D game.
- docs/3d-plan.md: the 3D engine, piece by piece.
- docs/crash-reports-plan.md: crash reports from released editors (log file, crash handler, symbols).
- docs/docs-site-plan.md: the online docs site and DS onboarding course (read its *Catching up*).
- docs/docs-overhaul-plan.md: the rework of that site (menu, audience, look); wins over docs-site-plan.md.
- docs/agents-plan.md: duality for coding agents: these notes, notes for games, checking a game from a terminal.
- docs/engine-limits-build-plan.md: changing an engine limit without compiling the whole engine again (done).
- docs/perf-plan.md: the 2026-12-23 performance pass (editor and DS frame), its measurements and what is open.

Not split into pieces: docs/2d-todo.md (what 2D still lacks) and docs/editor-plan.md (the editor's design,
agreed 2026-11-26).

## Commands (Windows, from the repo or a project folder)

| What | Command |
|---|---|
| Build a game | `build` in its folder (`build clean`, `build pc` for the PC host, `build registry`). Engine objects are shared in `duality/build/engine/`, but for the files a game's own engine limits reach (`tools/dllimits`; `bash tools/check_limit_reach.sh` in the MSYS2 shell after changing how limits are used, and before a release); after an engine change one DS + one PC build and the tests are enough |
| Run | `run` (melonDS), `run desmume`, `run pc`; `run level3` starts in another scene. PC host keys: F2 shapes, F3 lid, F4 resource monitor, F5 restart, F6 pause, F7 step; `--mute --paused --monitor --scale N`. Replays (no window, no focus): `--input SCRIPT --frames N --capture F1,F2 PATH --print NODE:PROPERTY`, `--record SCRIPT` (site/internals/pc-host.md, "Replays"). `run step`: a program plays it frame by frame, reading nodes in between ("Stepping"). On the DS: `build REPLAY=SCRIPT` -> `build/ds-replay/NAME.nds` plays it and shows the worst second's frame times at the end; with `PROFILE=1` too, what the time goes to (`tools/ds_profile.py`; use it before optimising). `build CHECKS=LIST` plays a list of them in one ROM and reports a checksum of the game's state after each (`duality/replay_checks.h`, `tools/compare_checks.py`) |
| Tests | `tools\test.cmd` (`tools/test.mk`: the engine, `editor/document` and the editor's other plain-C++ parts) |
| Editor | `tools\editor.cmd [GAME_FOLDER]`; `tools\editor.cmd build` builds only (fails to link while the editor runs) |
| Debug the PC host | VS Code in `duality`, F5 (`build pc DEBUG=1`, gdb; stops at panics and UBSan traps) |
| Log / measure | `debug::log("x %d", x)` (PC terminal; melonDS's log); `platform::ticks()` / `ticksToMicros` |

Toolchain: BlocksDS via MSYS2 + Wonderful at `C:\msys64` (`tools/build.cmd` sets it up; the editor finds one
with `editor/project/builds/toolchain_finder.h`, docs/toolchain-plan.md); PC code uses UCRT64 GCC 16
with SDL3 (from bash: `PATH=/c/msys64/ucrt64/bin:$PATH`). Never a bare `g++` (an old GCC 9 may come first).
`tools/dldoc` (docs.json, the editor's reference) uses libclang (UCRT64 `clang` package; no other
LLVM may come first on PATH); its tests are a second program, `build/tests/dldoc_tests.exe`.
Emulators: `run` starts the ones in `..\emulators\` (`tools/run.cmd`), or those that the variables `MELONDS`
and `DESMUME` name. From PowerShell run `.cmd` files as
`& "$env:SystemRoot\System32\cmd.exe" /c ".\build.cmd"` (a MinGW `cmd` may shadow it). GCC fails in a
shell without `TMP`, as some agents' Bash tools are. Use the `.cmd` files, or `C:\msys64\usr\bin\bash.exe -lc "make ..."`
with `MSYSTEM=UCRT64` and `CHERE_INVOKING=1`; that login shell doesn't see Windows' git.

## Working here

- **Every text file is LF** (`.gitattributes`). Never make multi-line changes with `sed -i`.
- Never claim a visual result, or one on a DS, that nobody has seen. Say where it was seen: the PC host,
  melonDS or a console.
- These notes are `AGENTS.md` files, read by any coding agent. The `CLAUDE.md` beside each only imports it,
  for Claude Code: never write in it.
- Where things are, before searching: the map below, then the folder's own `AGENTS.md` where it has one.
- Games build against the engine folder they name, so half-done engine work breaks their builds. With games
  beside it, change the engine in a git worktree of its own.

## Keeping it navigable

The reorganisation (done 2026-12): docs/reorg-plan.md records its steps and the unused functions kept on purpose.

- **Includes point down the layers only** (core -> platform -> render/audio/save -> nodes -> editor; inside
  a folder, its order). An operation joining two concepts lives with the higher one. **Enforced** by
  `tools/check_layers.py` (run by `tools/test.cmd`): its `LAYERS` / `ORDERS` tables are the truth; a new
  subfolder with an order goes into `ORDERS`; `ALLOWED` lists known debts (never add to it to pass a test
  without the maintainer's say).
- **Survey with the script, not by reading files**: `python3 tools/check_layers.py --graph [FOLDER]`
  (includes between a folder's parts, what it uses, who uses it), `--why A B` (the include lines).
- **A folder past 25 code files is split by subsystem** (2d / 3d / text / physics), not by kind of file
  (the check fails; test folders count too, split as their sources are). The other way: **merge a file or folder that has no users of its own, no separate
  test and no layer boundary to protect**; a small file with a specific name is fine.
- **A large subsystem has a short `AGENTS.md`** (20-40 lines): its layers, where to start reading,
  invariants, gotchas. Intent only, no file listings that go stale. Update it in the same change
  (`tools/check_notes.py`, run by the tests, fails on a backticked path that no longer exists).
- **Comments in code say why and what a reader must not break**, at the place it applies. Narrative that
  spans files belongs in the folder's AGENTS.md or its docs/ page, not repeated in each header.

## Map

- **Engine layers** (`duality/`, top-level folders are layers, subfolders roles): `core/` (`math/` with
  `scalar/` -> `linalg/` -> `geometry/`, `memory/`,
  `input/`, `navigation/`: grid path search and its bake; `state_machine.h`: a script's states) -> `platform/` (`nds/` with `arm7/`: the DSi system
  controls' ARM7 side, `pc/`, `os.h`, `display_state.h`, `screen_plan.h`, `vram_recipe.h`: the only
  place that names VRAM banks; `three_d/`: 3D commands (`gx_command.h`, `geometry_list.h`), texture
  formats and memory books; `pc/ds_display/`, `pc/ds_sound/`: the PC's SDL-free models of the DS hardware) -> `render/` (`text/` -> `textures/` -> `2d/`,
  `3d/`), `audio/`,
  `save/`, `story/` (ink stories the engine holds, over the vendored inkcpp), `translation/` (strings.csv's text in
  the current language), `items/` (the item kinds from data/items.json, `ItemBag`), `flags/` (data/flags.json, `GameFlags`) -> `nodes/` (`object/` Node, registry, signals, groups; `tree/` SceneTree, SceneStage, tweens, Timer, keyframe animations, transitions;
  `servers/` the passes that walk the node types: renderers, physics servers, GUI input; `io/` scene files; node types in `2d/` (its AGENTS.md), `3d/` (with `physics/`, `navigation/`, `sprites/`), `audio/` (the players: plain, 2D and 3D), `gui/` (with `containers/`), `dialogue/` (DialogueRunner); `lockstep/`: wireless play: the `LocalSession` node, the session behind it, the input exchange, the game state's checksum) -> the game. Tests mirror the folders.
  `duality/asset_pipeline/` (the files a person edits and their converters: `project/` -> `art/` ->
  `sound/`, `fonts/`, `maps/`, `models/`, `navigation/` -> `scenes/`; `source_code/`) and `tools/` (the programs, `dlscene`)
  are PC-only, never in a ROM; so is
  `duality/pc_tools/` (the PC host's resource monitor and scene reloading, above asset_pipeline/, hooked into
  `platform/pc`).
- **Wi-Fi link to a DSi** (docs/learning/remote-run.html): the DSi's end in `duality/platform/nds/dsi_link/` (built with
  `DL_LINK`: `build DEBUG=1` -> `build/ds-debug/NAME.nds`, and dlreceive; `resident_loader` also with
  `START_PROGRAMS := 1`, for `os::startProgram`); `dsi_link/`: `protocol.h` (messages),
  `receive/` (dlreceive.nds), `send/` (the PC side: `sender.cpp`, `dsi_watcher.cpp`; `tools\dlsend GAME.nds [--watch]`; the
  editor's Project > Watch the DSi, `editor/project/builds/dsi_watch`). The editor's Play target
  "DSi (Wi-Fi)" (R5): `game_runner` + `dsi_link/send/dsi_choice`, panel `editor/panels/output/dsi_panel`.
- **`hardware_probes/`**: small ROMs, most of them raw libnds, each answering one hardware question; kept as the record of a measurement that code and docs cite, not maintained, and left out of the release zips (`wifi/`: R0's
  round trips and speed; `dual_3d/`: 3D on both screens; `float_cost/`: `fx12` against `float`, in cycles; `multipass/`: one picture in two halves; `power_button/`: the DSi power chip's raw presses and the time it allows, C2; `local_wireless/`: C3a's host and join, round trips and packet sizes; `camera/`: the DSi cameras' speed and cost, E10a; `camera_turn/`: what the camera sees while the player turns, E10d; `ink/`: what inkcpp costs, D0). Not part of the engine; outside the layer check.
- **Editor** (`editor/`, above everything; its AGENTS.md): `document/` (plain C++, tested:
  `scene_queries/` -> `undo/` -> `tree_edits/`, `value_edits/` -> `open_scenes/`; its AGENTS.md) ->
  `output_log/` -> `project/` (`game_folder/`, `node_types/`, `builds/`: Play and export) -> `widgets/` (ImGui pieces
  drawn the editor's way, the command list) -> `canvas/` (`preview/`: the scene in the real
  engine; then `source_tab/`, `view_2d/` (with `gizmos/`), `view_3d/`) -> `panels/` (`scene/`, `assets/`, `output/`; Docs,
  project settings) -> `app/` (EditorApp: `editor_app.cpp` frame and life cycle, `editor_commands.cpp` every
  command, `editor_menu_bar.cpp` menus and Play). `icons/`: 16x16 pixel PNGs, README. Panels and the canvas
  change scenes only through commands. Its known limitations: docs/editor-plan.md, section 12.
- **Games**: node types + art + `scenes/*.scene.json` (+ `materials/*.material.json` for 3D), no `main()`. A script is one header in `source/`
  (`DL_NODE`, code in the class, globals `inline`; the build writes its `DL_TYPE`). `project.json` (title,
  start scenes, console DS/DSi, collision layers, screen plan), `input.json` (actions), `data/*.json` (data tables, which scripts read through the generated tables.h; `data/items.json`: the item kinds; `data/flags.json`: the game's flags), `files/` (packed into the ROM as it is, read with `rom::`, `duality/platform/rom.h`). Showcase:
  `examples/showcase`. `templates/`: views and objects a game copies in (`crates/`, `dialogue/`, `items/`, `lobby/`, `menus/`, `messages/`; the editor's Templates menu, one submenu per folder's `template.json`). 3D levels with light baked by Blender scripts: docs/baked-3d-art.md (budgets, the
  scripts' recipes, every pitfall found), worked examples `examples/hilltop` and, in the cartoony look, `examples/hedge_wizard` (its AGENTS.md: how to add art in that style).
- **Subsystems and their walkthroughs** (in `docs/learning/`): scenes, instances, scripts, Dual/Single layout (scenes.html); art
  (art.html); maps (tilemaps.html); sound, chip sounds, microphone (sound.html); streamed music
  (streaming.html); compositor, windows, line effects (compositor.html); screen plan (screen-plan.html);
  ScreenEnvironment, modulate, slides (transitions.html); 3D hardware and bank recipes (3d.html); physics (physics.html); save data (save-data.html);
  Keyboard (keyboard.html); text (text.html); the hardware (ds-video.html).

## Rules

- **No libnds outside `duality/platform/nds/`**; `core/` and `nodes/` compile on the PC (the test build
  enforces it). `core/math/scalar/intrinsics.h` is the single `#if defined(__NDS__)` switch.
- **`Engine` (Main, Sub) vs `Screen` (Top, Bottom)**: everything below `SceneStage` is per engine; only the
  stage's API, scene files' `"screen"` and the stylus speak of physical screens.
- **DMA from CPU-written memory needs `DC_FlushRange` first**; the ARM7 writes main RAM behind the ARM9's
  cache (invalidate before reading). melonDS emulates neither: such bugs show only on hardware. DMA can't
  read DTCM (the stack). Never write VRAM 8 bits at a time.
- **No heap allocation during gameplay**: bump allocators and pools, with clear panics when full.
- **All gameplay maths in fixed point** (`fx12`), never `float`. General maths goes in `core/math/`.
- **Measure on the DS, not the PC.** Per-line or per-sample code is `DL_HOT` and does its per-frame work once.
- **UBSan traps in the PC host and tests**: use unsigned types or masks where wrapping is meant.
- **Engine classes use `engineEnterTree` / `engineExitTree` / `engineProcess`**; `onEnterTree` / `process`
  are the game's.
- **Tooling must not cost the DS space or time**: tool-only data lives PC-side (records the PC host hands in,
  the PC platform layer).
- **Every registered type, property, signal, method and enum value has a `///` doc** (the editor's
  tooltips): what it does, units, range, limits the user can act on; no internals, no Godot. Inspector hints
  are tags in the block (`@range`, `@flags`, `@group`, `@multiline`, `@showIf`). A test fails on an
  undocumented member.
- **Input goes through actions** (`input::pressed("jump")`); the microphone is input (`input::micLevel`, the
  `Mic` button). The console is `os::` (clock, owner, battery, backlight, lid); never libnds's sleep.
- **Game code, Godot's way**: animate with tweens (`createTween().tweenProperty(...)`), not counters; draw
  order is `zIndex` (+ `ySortEnabled`); scrolling is a `Camera2D`, HUDs a `CanvasLayer`; text is `Label`s
  (`debug::printAt` is for development); solid things are physics bodies; save data is a `DL_SAVE` struct.
- Scene files have one canonical layout (`dlscene --format`, `duality/asset_pipeline/scenes/scene_file.h`); node names are
  PascalCase. The editor's own node flags (`editable`, `locked`, `grouped`) are checked by the converter
  and ignored by the game.
- New engine logic and every bug fix get a test (one that fails without the fix; `tests/`, or `duality/core/tests.cpp` for compile-time ones). One class per file.
- Every C++ feature used has an entry in docs/cpp-reference.html (`ENTRIES`).
- Every page a person reads (docs, README, commit messages) follows docs/writing-guide.md. An interactive
  walkthrough in `docs/learning/` is optional, made when someone wants to study a piece.
- Engine macros use `DL_`; includes are `"duality/..."`.
- Third-party code goes in `third_party/<name>/` with its licence and a README (version, source, hash, local
  changes), credited in CREDITS.md. Projects only read for ideas are never copied from: write our own code
  and name them in CREDITS.md's "Referenced" section with what was taken and how it was adapted.
