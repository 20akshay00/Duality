# pc_tools

The PC host's tooling that reads the game: the resource monitor (F4), scene files watched and reloaded
(F5), collision shapes (F2), the monitor's selection outlined in the game. PC only: the DS build, the
converter and the tests leave this folder out (except `node_values` and `remote_answers`). Layer: above `duality/asset_pipeline/` (scene files go through the
converters), below `editor/`.

## How it is wired

`platform/pc` can't include this folder, so it calls `pcToolHooks()` (`platform/pc/pc_tool_hooks.h`).
`pc_tools.cpp` holds the tools' state and fills the hooks in (`pc_tools::install`, called by
`platform/pc/main.cpp`). Start reading there.

- `monitor/`: `MonitorWindow` (a second SDL window, Dear ImGui), `ResourceSnapshot` (counters read from
  the engine's own books), the panels, `effect_log.h`. Design: docs/editor-plan.md, section 5.14.
  `monitor_style` is also the editor's visual identity (the editor compiles it).
- `scene_files`: converts every scene file at start-up and polls for saves. Design: docs/learning/pc-host.html,
  section 4.
- `collision_shape_overlay`: F2.
- `node_values`: `--print NODE:PROPERTY` as text, written by the `quitting` hook before the scene unloads.
  Plain C++ (the tests compile it).
- The editor's Remote tree (F12b, `--remote`; docs/archive/architecture.md, "The Remote tree"): `remote_messages.h` the
  messages (the editor includes it), `remote_link` reads stdin on a thread and answers between frames
  (the `answerEditor` hook), `remote_answers` the answers and live edits (plain C++, tested).
- `step_session` (`--step`): a program plays, a few frames at a time. The `nextStep` hook answers requests
  from stdin, on the game's thread, until one asks for frames. It uses `remote_answers` for all that reads or
  changes nodes. Only answers may reach stdout: it sends the rest of the host's output to stderr.

## Invariants

- Tooling costs the DS nothing: what the monitor needs is read here or handed in by the PC platform,
  never kept by the engine for it.
- The monitor reads the engine after the frame is built and never changes the game, apart from the
  console stand-ins it is meant to set (`platform/pc/pc_console.h`: battery, mic blow).
- Live edits (the Remote tree's and a stepping program's `set`) are the one change to the game's nodes from here: made between frames,
  on the game's thread, through registry setters, never kept past the run.
