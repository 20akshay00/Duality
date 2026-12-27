# The editor: the document, commands and the live preview

The editor is one PC program for every game, an SDL3 window drawn with Dear ImGui's docking branch
and laid out like Godot's. It links the engine, the PC host's display emulator and the asset
pipeline's converters, so its preview of a scene is the real engine's picture of it. It never runs
a game's own code. Builds, the PC host and the emulators run as child processes, and their output
comes back to the Output panel through pipes.

```text
 panels / canvas  --(commands)-->  document  --(rebuild)-->  preview SceneTree  -->  canvas
       ^                              |
       '-------- read each frame -----'      project: settings, builds, processes, file watching
```

## The document

`editor/document/` is the editor's model of an open scene: the scene file's data as a `SceneFile`
(with its comments kept), the edits to it, and what is selected. It is plain C++ with no SDL or
ImGui, so the tests build and check all of it (`tests/editor/document/`). Values stay engine values
(`fx12`, whole pixels). A drag converts the mouse's floating-point position into a snapped engine
value once, so what the editor saves is what the DS loads.

The canonical JSON writer reads and writes the file, as `dlscene --format` does. A scene saved by the
editor and the same scene formatted by the converter are the same text.

## Commands and undo

Every change to a scene is a **command**, a `SceneCommand` with `apply()` and `revert()`. The
panels and the canvas never change a `SceneFile` directly. They make a command and hand it to the
scene's `SceneDocument`, which applies it and keeps it in that scene's `UndoHistory`. Each open
scene has its own history, and saving does not clear it.

- `revert()` restores exactly what `apply()` changed, order and comments included, so the saved
  file reads the same after an undo.
- Commands that add, delete or move nodes (`tree_edits/`) snapshot the node and connection lists,
  which is cheap because scenes are small. Commands that change values (`value_edits/`) store the
  old value.
- A command that moves or renames nodes rewrites every "parent" path and connection that names
  them (`scene_queries/scene_paths.h`).
- A `CommandGroup` makes several commands one undo step.

Edits to files that are not scenes have their own history: keyframe animations keep snapshots of
their JSON, and the Story and Strings panels keep their own undo while they have the keyboard.

The editor's own actions are `AppCommand`s with names and shortcuts, registered in
`editor/app/editor_commands.cpp`. Menus, the command palette and shortcuts all run the same
`AppCommand`, and a panel shows one with `AppCommandList::menuItem` instead of its own copy.

## The live preview

`PreviewScene` (`editor/canvas/preview/preview_scene.h`) holds the visible tab's scene in a real
`SceneTree`. The scene's text is converted in the editor's mode, where game types load as their
engine base types, and loaded with the engine's own loader. No game code runs: no `ready()`, no
`process()`, and no sound. Textures, fonts and maps come from the game's files, converted in memory
by the same converters the build uses.

The conversion runs on a worker thread (`AssetLoader`, `editor/project/node_types/asset_loader.h`).
A game never built in its folder has no cache of its 3D textures, and encoding them takes 26 s for
examples/looktest and 44 s for examples/wizard; the editor stays usable meanwhile. The worker
(`ProjectAssets::convert`) only makes data and registers nothing, since the engine's lists
(`Texture::find` and the others) are read by the preview on the user interface thread without locks.
The finished data is registered there in one step (`ProjectAssets::adopt`), after the previews are
unloaded, and the preview is rebuilt from the documents as they are then, so edits made during the
load are kept. Until then the canvas shows what is converting in place of the preview on a game's
first load, and keeps the old preview with a line over it on a reload. A reload asked for during a
load cancels it and starts once the worker has stopped at its next file, so two workers never share
the converters' settings. Registering everything under a lock was the alternative; every lookup in
the engine would then have to take it, on the DS too.

The tree is rebuilt whenever the document changes. During a drag, the canvas moves the live node
and rebuilds once the drag ends. The screens view draws the tree with the engine's `Renderer` into a
`DisplayEmulator`, so it shows the DS's two screens with the hardware's limits. 3D nodes go into
the preview's own `GeometryList`, as in the game. The list records which node each call draws, so a
click on a 3D pixel selects its mesh. The free 3D view builds its own list from the same tree and
draws it with the PC's model of the 3D hardware, on threads kept between pictures. The picture is cut into
about four bands of rows per thread, and each thread takes the next band left, so a crowded band
(the ground under a sky) doesn't hold up the others.

Both pictures are drawn again only when what they show may have changed. `PreviewScene::changes()`
counts rebuilds and `update()` calls, and whatever moves a preview node (a drag, an animation or
particles preview playing) calls `update()`. The 3D view also compares its camera, the selection and
its size. The screens picture (`screens_picture.h`) is drawn a few frames more after a change,
because the display model finishes some VRAM work a frame late, and every 30 frames anyway, for any
change the count misses.

The editor's platform layer (`preview_platform.h`) has no window, input, sound or save data. There
`core::panic` throws an `EnginePanic` instead of ending the program, so a scene the engine cannot
load shows as a problem in the editor.

## The project

`editor/project/` is the open game, mostly plain C++ and tested:

- `game_folder/`: the game's files, the FileSystem panel's operations, and the view templates a game
  copies in.
- `node_types/`: the type catalog read from the game's `registry.json`, and what depends on it
  (script templates, signal connections, configuration warnings).
- `builds/`: Play and export (`game_runner.h`), the registry build, the build's problems, the
  running game's Remote tree, and the search for the toolchain.
- `stories/` and `strings/`: an ink story's outline and play-through, and strings.csv.

The editor watches the game's `source/` folder. When a script is saved, it runs the registry build
in the background, which compiles only the changed game files and runs `dlscene --registry`, then
reloads `registry.json` and refreshes the Inspector. A new property in a script therefore shows
without a restart of the editor. When the game runs in the PC host, the editor talks to it over the
host's standard input and output, one message per line.

"Restart on save", in the list beside the Play button and off by default, makes that same build
produce the PC game as well. The old game runs until the new one is linked, and a failed build leaves
it running. The game reports its scenes and its window's place whenever they change, so the new
process opens in the same scene and the same spot, without taking the keyboard. The scene starts from
its beginning: variables and positions are not carried over. Two players begin again where Play began,
since a restart ends their wireless session.

## Decisions

**The editor links the engine.** The preview is the engine's own loader, renderer and display
emulator, so the canvas shows the DS's two screens, and a scene's cost against the hardware's
limits stays on screen beside it. A web interface
(Electron or Tauri) was rejected because it cannot link the engine and would need messages for
everything. The cost is that the engine's globals (scene memory, VRAM, texture lists) assume one
tree, so the editor keeps one preview tree, the visible tab's, and switching tabs rebuilds it.

**No game code in the editor.** Game types show as their nearest engine type, and the Inspector
reads their properties from `registry.json`. One editor program serves every game, and a crash in
game code cannot take the editor down. Running game code inside the editor, as Godot's `@tool`
scripts do, is left for later, when game code can be built as a DLL. The cost is that a script's
own behaviour shows only in the running game.

**Files are the truth.** Every edit is an edit to a scene file, a map, `input.json` or a source
file, in the formats the build already reads. The editor keeps no project database of its own, so a
scene edited by hand reloads in the editor, and every change diffs cleanly in git.

**Immediate mode.** Dear ImGui redraws every panel from the document each frame, so panels keep no
copy of the scene to keep in sync. They hold only view state, such as scroll positions and folded
rows.

**Idle when nothing moves.** Immediate mode draws every frame, but a frame without input or
anything moving on its own draws the same picture. After 750 ms without input, while nothing
animates (`EditorApp::movingOnItsOwn`: a build or the running game, a preview playing, a model
turning, a drag, a text cursor), the main loop waits for an event, waking four times a second (ten
while the DSi is watched) for what it polls. The cost is that something new that animates without
input must be added to that list, or it moves at four frames a second.

**NodeRefs follow at the document.** A command that moves or renames nodes reports where each path
went (`SceneCommand::pathAfter`), and `SceneDocument::execute` wraps it in `FollowNodeRefsCommand`,
which rewrites the `NodeRef` values that no longer lead to their node. Undo takes back both as one
step. A new tree command only has to report its paths. The document layer doesn't know the game's
types, so the app tells it which properties are `NodeRef`s. The cost is a pass over the scene's
properties for each move or rename, and paths in other files are left as they are.

**Pipes, not sockets.** The editor always launches the game, so the child process's standard input
and output are already there. Pipes need no ports and raise no firewall prompts, and the PC host
works on its own when no editor reads them.

## Folders

- `editor/document/`: the scene as data, commands, undo, open scenes (plain C++, tested)
- `editor/project/`: the open game, builds and Play, the type catalog
- `editor/canvas/preview/`: the scene in the real engine, and the editor's platform layer
- `editor/canvas/view_2d/`, `view_3d/`: the world views and their tools
- `editor/panels/`: the scene tree, Inspector, FileSystem, Output, Story and Strings panels
- `editor/widgets/`: ImGui pieces drawn the editor's way, and the command list
- `editor/app/`: `EditorApp`, the frame, every command, the menus
- `tests/editor/`: the tests of the plain-C++ parts
