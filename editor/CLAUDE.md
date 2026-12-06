# editor

The duality editor: an SDL3 window drawn with Dear ImGui (docking), Godot-shaped. Design:
docs/editor-plan.md; look: docs/editor-identity.html. Built by `editor.mk` (`tools\editor.cmd build`); its
plain-C++ parts are tested by `tools/test.mk` (`tests/editor/`).

## Layers, lowest first (`ORDERS` in `tools/check_layers.py`)

- `document/`: the open scene as data and undoable commands, no ImGui (its own CLAUDE.md).
- `output_log/`: the Output panel's messages and their colouring. It sits low because `project/`'s builds
  write to it.
- `project/`: the open game: its files, types (`type_catalog.h`), Play and export (`game_runner.h`), file
  operations. Mostly plain C++ and tested.
- `widgets/`: ImGui pieces drawn the editor's way, holding no editor state: the slim checkbox, tight
  tooltips, `text_input`, pixel icons and logo, `tree_row` (both trees' rows), the focus border, drag
  payloads, the screen plan's fields, and `AppCommandList` (named commands with shortcuts, drawn as menu
  items). Above `project/` because the icons read the type catalog.
- `canvas/`: the scene drawn by the real engine (`preview_platform.cpp`), gizmos, the 3D view.
- `panels/`: `scene/` (scene tree, inspector, signals and the dialogs that act on nodes), `assets/`
  (FileSystem, asset inspector, chip sounds, quick open), `output/` (Output, Problems, DSi); Docs and
  project settings at the top. The three don't include each other.
- `app/`: `EditorApp` (start here: `editor_app.h`), `editor_app.cpp` frame and life cycle,
  `editor_commands.cpp` every command, `editor_menu_bar.cpp` menus and Play; per-user settings, the command
  palette, the external code editor and the window's place on the desktop.

## Invariants

- Panels and the canvas change a scene only through `document/` commands, so undo sees every change.
- Menus, the palette and shortcuts run the same `AppCommand`s (registered in `editor_commands.cpp`); a
  panel shows a command with `AppCommandList::menuItem`, never its own copy of the action.
- A helper used by more than one panel or by the canvas goes in `widgets/`; one that knows the open game
  goes in `project/`.
- Prefer `editor_checkbox.h` and `editor_tooltip.h` to ImGui's own, so rows line up and tooltips stay tight.
