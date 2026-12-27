# editor/document

The editor's model of an open scene: its file's data (a `SceneFile`, comments kept), the edits to it as
undoable commands, and what is selected. Plain C++, no SDL or ImGui, so `tools/test.mk` builds and tests
all of it (`tests/editor/document/`). Design: docs/editor-plan.md, sections 2.3 and 7.3.

## Layers, lowest first (`ORDERS` in `tools/check_layers.py`)

- `animation_file/`: an open keyframe animation file (`animation_file.h`), the Animation panel's data. It
  keeps its own undo (snapshots of the JSON), as it isn't a scene.
- `scene_queries/`: plain functions over a `SceneFile`. `scene_paths.h` (start here: a node's "parent" path,
  and the edits that keep paths consistent when nodes move) is what every command builds on; the rest
  answer what the panels and the canvas show (property values with instance overrides, instance insides,
  lock and group flags). They only read, except `movePaths`, which the commands call. Another
  scene's file is read through `kept_scene_files.h` (kept while its text is the same): panels ask
  every frame, and reading the JSON each time was most of their cost.
- `undo/`: `SceneCommand` (start here), `UndoHistory`, `CommandGroup` (several commands as one undo step),
  and `TreeEditCommand`, the base of commands that change the node list.
- `tree_edits/`: commands that change which nodes exist or where they sit: add, delete, duplicate, move,
  rename, reparent, make root, copy and paste, save branch as scene.
- `value_edits/`: commands that change values: a node's properties, type, flags and groups, the scene's settings
  and screen plan, signal connections.
- `open_scenes/`: `SceneDocument` (one open scene: file, history, selection, load and save) and
  `OpenScenes` (the tabs).

`tree_edits/` and `value_edits/` don't include each other.

## Invariants

- Panels and the canvas never change a `SceneFile` directly: they make a command and hand it to the
  `SceneDocument`, or undo misses the change.
- `revert()` restores exactly what `apply()` changed, order and comments included, because the saved file
  must read the same after an undo. Tree edits snapshot the node and connection lists (scenes are small).
- A command that moves or renames nodes must rewrite every "parent" path and connection that names them
  (`scene_paths.h`), and say so with `movesNodes()` and `pathAfter()`: `SceneDocument::execute` then wraps
  it in `FollowNodeRefsCommand`, which rewrites the NodeRef values (relative paths like "../sun").
