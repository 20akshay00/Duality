# editor

The duality editor: an SDL3 window drawn with Dear ImGui (docking), Godot-shaped. Design:
docs/editor-plan.md; look: docs/editor-identity.html. Built by `editor.mk` (`tools\editor.cmd build`); its
plain-C++ parts are tested by `tools/test.mk` (`tests/editor/`).

## Layers, lowest first (`ORDERS` in `tools/check_layers.py`)

- `document/`: the open scene as data and undoable commands, no ImGui (its own AGENTS.md).
- `output_log/`: the Output panel's messages, their colouring, and their copy in `build/logs/editor.log`
  (`log_file.h`); `build/crash-reports/` and which report the user was last shown (`crash_report_folder.h`). It sits low because `project/`'s builds write to it.
- `project/`: the open game, mostly plain C++ and tested; `project_list/`: the games on this machine (the
  project list's rows, the scan for games, rename and duplicate, and a new game's files with the
  per-user engine-folder record its build.cmd reads). `game_folder/`: its files and the FileSystem
  panel's operations on them, and the view templates a game copies in (`view_templates.h`); `node_types/`: the type catalog and what reads it (script templates, signal
  connections, configuration warnings, the preview's assets and the worker thread that converts them, `asset_loader.h`); `builds/`: Play and export
  (`game_runner.h`), the running game's Remote tree (`remote_scene.h`), the registry build, the build's problems, the DSi watch, the toolchain's search and its install or
  removal (`toolchain_install.h`), and the count of engine files a long build compiles (`engine_compile_progress.h`); `stories/`: the Story panel's compiles (`story_compiler.h`), a story's outline and
  its play-through on the engine's own `LoadedStory`, with a scratch bag over data/items.json (`registered_item_table.h`) and scratch flags over data/flags.json (`registered_flag_table.h`); `strings/`: strings.csv as the Strings panel edits it
  (`string_sheet.h`) and a key's rename into the scenes (`key_rename.h`). The six don't include each other, but for `story_compiler` running programs with `builds/`.
- `widgets/`: ImGui pieces drawn the editor's way, holding no editor state: the slim checkbox, `text_input`, `text_match` (a filter's match), pixel icons and logo, `tree_row` (both trees' rows), the focus border, drag
  payloads, the screen plan's fields, `property_fields/` (a property's field by its type, for the Inspector, the Animation panel and materials), and `AppCommandList` (named commands with shortcuts, drawn as menu
  items). Above `project/` because the icons read the type catalog.
- `canvas/`: `preview/` (the scene in the real engine, `preview_platform.cpp`; textures made from its art;
  the language it shows, `preview_language.h`)
  -> `source_tab/` (the scene file read-only), `view_2d/` (the world view, transform tools, `gizmos/`) ->
  `view_3d/` (the free 3D view drawn by the PC's models of the DS 3D engines; it reuses view_2d's
  `CanvasPoint`). `canvas_panel.h`, loose at the top, puts the tabs together.
- `panels/`: `scene/` (scene tree, inspector, signals, groups, the Animation panel's timeline and the dialogs that act on nodes), `assets/`
  (FileSystem, asset inspector, chip sounds, materials, quick open), `output/` (Output, Problems, DSi), `story/` (an ink story's text editor, vendored ImGuiColorTextEdit, and its play-through), `strings/` (the
  Strings panel); Docs, project settings and the project list (shown while no game is open) at the top. The
  five don't include each other.
- `app/`: `EditorApp` (start here: `editor_app.h`), `editor_app.cpp` frame and life cycle,
  `editor_commands.cpp` every command, `editor_menu_bar.cpp` menus and Play; per-user settings, the command
  palette, the external code editor and the window's place on the desktop.

## Invariants

- Panels and the canvas change a scene only through `document/` commands, so undo sees every change.
- Menus, the palette and shortcuts run the same `AppCommand`s (registered in `editor_commands.cpp`); a
  panel shows a command with `AppCommandList::menuItem`, never its own copy of the action.
- A helper used by more than one panel or by the canvas goes in `widgets/`; one that knows the open game
  goes in `project/`.
- Prefer `editor_checkbox.h` to ImGui's checkbox, so rows line up. Tooltips are ImGui's own: their padding is
  `style.TooltipPadding` (set in `applyScale`), so none needs pushing. A toolbar control's tooltip is
  `toolbarTooltip(id)`, its text an entry in `widgets/toolbar_help.cpp` (also the Docs panel's Toolbars page).
- The Story panel's text editor isn't an ImGui text field: while it has the keyboard the app's shortcuts
  stand down (`StoryPanel::textFocused`), or Ctrl+Z would undo a scene edit. The Strings panel's
  own undo works the same way (`StringsPanel::focused`).
- Every gap and padding the editor sets comes from `widgets/editor_metrics.h` (scaled, on the 4 px grid);
  `tools/check_spacing.py` fails on a number in a `SameLine` gap or a pushed padding.
