# The Duality editor: plan

> Drafted and agreed in outline 2026-11-26 (details may change as it is built). Builds on the Phase 3 decisions in
> [phase-log.md](learning/phase-log.md) ("Phase 2 and 3"): Dear ImGui (docking) on SDL3, linked with the
> engine; a canvas with both screens; an inspector driven by the registry; Play on the PC host and in
> melonDS.

## 1. What the editor is

**A scene editor for a DS engine, not a general-purpose engine.** Its layout and vocabulary follow
Godot: a scene tree, an inspector, signals, instances, Play. It differs from Godot in three ways.

1. **The DS is always visible.** You see two screens, the gap between them, and what the hardware
   allows. The cost of a scene stays on screen next to it: sprites out of 128, affine matrices out
   of 32, VRAM per bank, scene memory. A property shows only the values the hardware can display
   (section 4.5, "modulate").
2. **Files are the truth.** Every edit is an edit to a scene file, a map, an `input.json` or a
   source file, in the formats the build already reads. The editor keeps no project database of its
   own. A scene edited by hand reloads in the editor. Everything diffs cleanly in git.
3. **The editor runs no game code (v1).** Game types (`Walker`, `Coin`) come from
   `registry.json`, as data. On the canvas they draw as their nearest engine type (Walker as a
   CharacterBody2D). One editor program serves every game, and a crash in game code can't take the
   editor down. Running game code inside the editor (Godot's `@tool`) comes later, with game code
   as a DLL (section 6).

**Out of scope:** 3D, general scripting, plugins, asset stores, and anything else a small DS game
doesn't need.

## 2. Ground rules for the interface

### 2.1 Focus (Godot is inconsistent here)

- **One panel has focus at a time**, marked by an accent border. A mouse click focuses the panel
  under it. Hovering never moves focus. The scroll wheel is the one exception: it scrolls the
  hovered panel, as everywhere else.
- **Shortcuts have three scopes:**
  - **Global**, which work everywhere, even in text fields: `Ctrl+S`, `Ctrl+Z`, `Ctrl+Shift+Z`,
    `F5`, `F6`, `Ctrl+P`, `Ctrl+Shift+P`.
  - **Panel**, which go to the focused panel: `F2` renames in the tree, `Del` deletes there and on
    the canvas.
  - **Text**, inside a text field.
- **A key never goes to a panel that doesn't have focus.**
- **Esc** leaves a text field first, then a modal dialog, then the selection.
- **Edits commit on Enter or on losing focus.** A whole drag is one undo step. Esc in a field
  restores the old value.
- **Dialogs are rare and searchable.** Typing filters at once, arrows move, Enter accepts.
- **Every command is in the command palette** (`Ctrl+Shift+P`) with its shortcut. Menus and
  tooltips show the same shortcut. Shortcuts are rebindable, stored in a user settings file.

### 2.2 Tooltips and help

- Every inspector property, node type, signal, method and toolbar button has a tooltip: the first
  sentence of its documentation (section 5.12), its type, its default, and its shortcut.
- The tooltip appears after a short delay. Holding `Alt` shows it at once.
- `F1` opens the full documentation for whatever is hovered or selected.
- A toolbar control's tooltip is two lines: its name and shortcut, then the first sentence of its help.
  The whole help is on the Docs panel's Editor > Toolbars page (`editor/widgets/toolbar_help.h`), where
  `F1` over the control opens it. A test keeps each line within 64 characters.

### 2.3 Undo

- There is one undo history per open scene.
- Commands are reversible edits to the scene's data (set a property, add a node, reparent,
  connect).
- Saving doesn't clear the history.
- Edits to other files (the input map, project settings) have their own history.

## 3. Layout

```
+---------------------------------------------------------------------------------------+
| File  Edit  Scene  Project  Debug  Help      [> PC] [> DS]  [budget: 37/128 spr ...]   |
+--------------+---------------------------------------------------------+--------------+
| Scene tree   |  [world.scene] [walker.scene] [coin.scene]               | Inspector    |
|  World       |  +-----------------------------------------------------+ |  Walker      |
|   level      |  |                World view (pan / zoom)             | |  (Character- |
|   Walker  #  |  |    +--------+                                       | |   Body2D)    |
|    sprite    |  |    | top    |  camera frames drawn as outlines      | |  position    |
|    camera    |  |    +--------+                                       | |  rotation    |
|   HUD        |  |    | bottom |                                       | |  ...         |
|              |  |    +--------+                                       | |  runSpeed  # |
|--------------|  +-----------------------------------------------------+ |--------------|
| Assets       |  Output | Problems | Debugger | Docs                      | Signals      |
+--------------+---------------------------------------------------------+--------------+
```

- Panels dock and the layout is saved. `#` marks a game type, or a property defined by one.

## 4. Engine work before the editor

These are needed by the editor but belong in the engine. Each is small. Most are useful on their
own.

1. **`Marker2D`** (missing; Godot's): a Node2D the editor draws as a cross of `gizmoExtents`
   pixels. It draws nothing in game. The map converter's untyped objects become Marker2Ds instead
   of plain Node2Ds.
2. **Polygons in scene files.** `CollisionShape::Polygon` points as a property (an array of up to
   8 Vector2s), which needs an array property type in the registry and the scene format. Without
   it, a drawn polygon can't be saved.
3. **Registry hints for the inspector**, as metadata on `DL_FIELD` (Godot's export hints):
   - a numeric range and step (a slider);
   - flags (collision `layer` and `mask` as 32 named checkboxes);
   - "multiline" for strings;
   - "file kind" for names (Texture, Scene, Sound, Font, TileMap) so a property gets a picker over
     the right assets;
   - a group ("Collision", "Floor") to fold the inspector.

   Hints go into `registry.json`. Enums (`DL_ENUM`) and angles (`DL_ANGLE`) already exist.
4. **Reference documentation: written, then extracted.** Today's comments are mostly
   pedagogical (how the hardware works, why a design), not reference ("what this property does,
   its units, its range"). So this is two pieces of work.
   - **A doc comment convention:** `///` on public classes, members, signals and methods.
     - The first sentence is the summary, used in tooltips.
     - The rest is the details: units (pixels per frame, frames), range, defaults, a short
       example where useful.
     - The pedagogical `//` comments stay as they are; the extractor ignores them.
   - **Writing them for every registered type**, engine first. The registry's list says what
     needs one. dlscene warns about a registered member without one, so gaps stay visible.
   - **Then extraction:** dlscene (or a small new tool) reads the `///` comments in engine and
     game headers and writes `docs.json` beside `registry.json`. The headers stay the single
     place docs are written.
5. **The loader's editor mode.** Construct a type the editor doesn't have as its nearest engine
   base, keep the unknown properties as data, run no `ready()` or `process()`. Report problems
   instead of panicking.
6. **Configuration warnings** (already noted in archive/architecture.md): each type lists what's wrong
   with its setup ("Area2D with no shape", "Keyboard with no label"). They show in the tree, the
   inspector and the Problems panel, and dlscene prints them.
7. **A project file** (`project.json`): game name, title, start scene, icon, named collision
   layers, DSi on or off. Today these live in the Makefile, which the editor can't edit safely.
   The Makefile would read the project file.
8. **Canonical scene JSON.** One writer with fixed key order and formatting. The editor and any
   tool produce identical files for identical scenes, so diffs show only real changes. A
   hand-written file is reformatted once, on its first save from the editor.
9. **Modulate, the DS way** (you asked whether it can be done now: it can't). The DS has no
   per-sprite colour tint. What the hardware offers instead:
   - **Palette variants:** a sprite picks one of 16 palettes, which gives recolours (a red enemy,
     a hit flash in white).
   - **Semi-transparency:** a sprite in semi-transparent mode blends with what's behind it at one
     alpha shared by the whole screen.
   - **Per-screen brightness:** fade to black or white (transitions already use it).

   **Recommendation:** expose `palette` and `blend` (normal or semi-transparent) on Sprite2D, and
   `brightness` on the screen. Don't expose a general RGBA `modulate` that the DS can't show. The
   inspector explains this in the property's tooltip.

## 5. Features

Each feature is tagged:
- **v1:** the first usable editor.
- **later:** after v1.
- **eng:** needs one of the engine items in section 4.

### 5.1 Project and files

- **v1:**
  - Open a game folder: one with a Makefile using `duality.mk`.
  - Recent projects.
  - New game from a template (an empty game, a platformer).
- **v1 (eng 7):** Project settings: name, title, start scene, icon (with a preview at DS size),
  named collision layers, DSi.
- **v1:** **Input map editor** for `input.json`. Actions, their buttons, and a "press a button"
  capture from keyboard or gamepad on the PC.
- **v1:** File watching. A scene, map or source changed outside the editor reloads, or, if it has
  unsaved edits, asks which version to keep.
- **later:** Rename or move a file and update every reference: scenes naming it and instances of
  it.

### 5.2 Scene tree panel

- **v1:** Tree of the open scene:
  - icon per type, name, and a `#` for a game type;
  - warning icons (eng 6);
  - a link icon on instances, which opens the instanced scene.
- **v1:** Select, multi-select (`Ctrl`/`Shift`+click), and rename (`F2`, or a double-click).
- **v1:** Drag to reparent or reorder; the order is the drawing and processing order.
- **v1:** Delete (`Del`) and duplicate (`Ctrl+D`), with names made unique.
- **v1:** Copy and paste nodes between scenes.
- **v1:** Add a child (`Ctrl+A`, section 5.3). Instance a scene (`Ctrl+Shift+A`, or drag a scene
  from the Assets panel).
- **v1:** Instances:
  - an instance's children are shown greyed;
  - "Editable children" lets you override properties inside it, written as `overrides`, the
    existing format;
  - "Open in editor"; "Make local" (expand the instance into plain nodes).
- **v1:** Save a branch as a new scene ("Save branch as scene"), which replaces it with an
  instance.
- **v1:** Change a node's type, keeping the properties both types have.
- **v1:** Filter box (by name or type).
- **later:** Hide or lock a node in the editor (canvas only; it doesn't change the game).

### 5.3 The "add node" dialog

- **v1:**
  - A searchable list of every constructible type: engine and game, from `registry.json`.
  - Shown as an inheritance tree, or a flat list while searching.
  - Favourites and recently used at the top.
  - The type's description from `docs.json` beside the list.
  - The keyboard alone works: type, arrows, Enter.
  - Abstract types (`CollisionObject2D`) appear greyed, as headings.

### 5.4 Scripts (game types)

In Duality a "script" is a C++ class derived from a node type and registered with `DL_TYPE`.
Attaching one means making that class and changing the node's type to it.

- **v1:** **Attach script:**
  - asks for a class name (default: the node's name), a base (default: the node's type) and a
    folder (default `source/`);
  - writes `name.h` and `name.cpp` (one class per file) from a template with `ready()`,
    `process()` and `DL_TYPE`;
  - sets the node's type, rebuilds the registry (section 5.11) and opens the files in your code
    editor.
- **v1:** **Open script:** the class's header in the code editor, at the class.
- **v1:** The inspector shows a game type's properties in their own section, under the class
  name.
- **later:** Detach (go back to the base type) and rename the class (it touches source files;
  done through the code editor's rename).

### 5.5 Inspector

- **v1:** Driven by `registry.json`. Properties are grouped by the class that declares them,
  base first, as in Godot. One editor per property type:
  - `int`, `fx12`: a draggable number field; a slider with a range hint (eng 3).
  - `bool`: a checkbox. `Enum`: a dropdown (shape kind, screens, focus mode).
  - `Vector2`: two fields, x and y. `Angle`: degrees, with a dial.
  - `Color`: a colour picker restricted to what the DS can show (15-bit: 5 bits per channel).
  - `String`: a text field (multiline with the hint).
  - `Texture`, `Scene`, `Sound`, `Font`, `TileMap`: a picker over the matching assets, with a
    thumbnail and drag-and-drop from the Assets panel.
  - `NodeRef`: a picker of nodes in this scene (a tree popup), or drag a node from the tree.
  - Flags (`layer`, `mask`): a grid of 32 checkboxes with the names from project settings
    (eng 3, 7).
- **v1:** A value that differs from the default is shown in bold, with a revert arrow. An
  overridden value inside an instance is marked too.
- **v1:** Multi-select edits the properties the selected nodes share.
- **v1:** Tooltips: the first line of the property's doc, its type, its default. `F1` opens the
  full doc.
- **v1:** Warnings at the top of the inspector (eng 6).
- **v1 (eng 3):** Group folding ("Collision", "Floor").

### 5.6 Canvas

- **v1:** **Two views of the same scene:**
  - **World view:** free pan and zoom over the whole scene and level, drawn by the editor
    (sprites, tile layers, labels at their positions). The cameras' screen rectangles are drawn
    as frames labelled "top" and "bottom".
  - **Screens view:** exactly what the DS shows, both screens and the gap, through the display
    emulator and the real renderer, from the scene's cameras, with the hardware limits applied.
    Read-only for placement, but you can select by clicking.

  **Recommendation:** default to the world view; toggle with `Tab`. The world view must exist,
  because a level is far larger than 256x192.
- **v1:** Tools:
  - select;
  - move (`W`), rotate (`E`) and scale (`R`), with handles on the selection;
  - pan (middle mouse or `Space`+drag) and zoom (wheel, toward the cursor).
- **v1:** **Snapping:** to a grid (8 px by default, a DS tile; configurable), to pixels (always:
  the DS has no subpixel drawing), and rotation in 15° steps with `Shift`.
- **v1:** Box select. Clicking cycles through overlapping nodes. Arrow keys nudge by 1 px, with
  `Shift` by the grid.
- **v1:** **Collision shapes drawn and edited on the canvas** (eng 2):
  - circle (radius handle), rectangle (edge handles), capsule;
  - polygon: click to add points; it rejects a non-convex or a ninth point, with a message saying
    why;
  - world boundary: a line with an arrow for up;
  - one-way shown with an arrow.

  The F2 outlines the PC host already draws, as editable gizmos.
- **v1:** **Gizmos**: editor-side drawing and handles per node type, in `editor/canvas/view_2d/gizmos/`.
  - There is one gizmo class per engine type that needs one, chosen by type name, falling back
    along the base chain. A game type uses its base's gizmo, since the editor runs no game code.
  - Each gizmo draws (in world view, never in the game) and may offer handles that edit
    properties through the undo history.
  - v1 set:
    - Node2D: position, rotation and scale handles;
    - Marker2D: a cross of `gizmoExtents`;
    - Camera2D: the screen frames and limits;
    - CollisionObject2D: the shape editors above;
    - RayCast2D: an arrow with a draggable tip;
    - Sprite2D and AnimatedSprite2D: bounds;
    - Background2D: the image's bounds;
    - Label and Control: their rectangles, with resize handles;
    - TileMapLayer: the map's bounds and grid;
    - Parallax2D: drawn at its scroll scale;
    - AudioStreamPlayer: an icon only.
- **v1:** Rulers, a grid, and the cursor's position in world pixels (and tiles).
- **later:** Guides; smart alignment between nodes; previewing Tweens and AnimatedSprite2D
  animations on the canvas.

### 5.7 Signals and Groups panels

- **v1:** For the selected node: its signals (from the registry, with their arguments) and, under
  each, its connections in this scene file.
- **v1:** **Connect:**
  - pick a signal, then a target node (a tree popup, or drag onto the tree);
  - then a method from the target type's `DL_METHOD` list, filtered to methods whose arguments
    fit.
  - Written as the existing `"connections"` entries.
- **v1:** Disconnect, and jump to the method in code.
- **v1:** **A method that doesn't exist yet:** the dialog gives a stub (the declaration, the
  definition and the `DL_METHOD` line) to copy, and opens the class's files.
  **Recommendation:** don't edit source files automatically in v1. A wrong edit to a C++ file is
  costlier than a copy and paste.
- **v1:** Incoming connections: on the target node, which signals point at it.
- **later:** Insert the stub automatically, in a marked place in the class's files.
- **Groups** (2026-12-21; until then a section at the foot of the Inspector, easy to miss): a
  third tab beside the Inspector and Signals. It lists every group a node of this scene file is
  in, with how many nodes are, each with a box ticked when every selected node is in it; a click
  puts them all in or takes them all out. A field adds a new group. Groups an instance gets from
  its scene are shown apart, read-only: they are changed in that scene.

### 5.8 Assets panel

- **v1:** The game folder by kind: `art/`, `sounds/`, `maps/`, `fonts/`, `scenes/`, `source/`.
  Thumbnails for art and maps.
- **v1:** **Import state per asset:** converted or not, and the converter's error if it failed
  (the same converters the build runs). Problems also go to the Problems panel.
- **v1:** **Cost per asset, the DS way:** tiles and bytes of VRAM, palette entries used, sprite
  size class, and the length and size of a sound. Shown in the tooltip and a details pane. Assets
  that are too big or badly shaped (e.g. not a valid sprite size) are flagged.
- **v1:** Previews: art with its Aseprite tags as animations, played; sounds and music played (on
  the PC host's audio); fonts as sample text; maps in miniature.
- **v1:** Drag onto the canvas: a texture makes a Sprite2D (a Background2D if larger than 64x64), a scene makes an instance, a map makes
  its layers' scene instance.
- **v1:** **Import:** drop files from the OS into a folder; they are copied in and converted.
  "Open in Aseprite / Tiled / default app" from the context menu.
- **later:** Unused assets (referenced by no scene and no code: a search).

### 5.9 Tiles and maps

- **v1:** **Keep Tiled as the map and tile set editor** (decided in 13: closest to Godot's
  TileSet). The editor shows maps on the canvas, instances them, shows a tile set's tiles with
  their collision shapes, animations and custom data (read-only), and opens them in Tiled. A map
  saved in Tiled reloads in the editor.
- **later:** Our own tile painting (brush, rectangle, fill, pick, flip) and tile set editing
  (collision shapes with the same gizmos as 5.6, custom data, animations). It is a large piece
  and Tiled already does it, so it waits until Tiled visibly gets in the way.

### 5.10 Code editor

Options considered:

| Option | For | Against |
|---|---|---|
| **A. External editor, well integrated** | Full C++ support (clangd / IntelliSense, the debugger) that we couldn't match | A second window |
| B. A text widget inside the editor (ImGuiColorTextEdit) | One window | No completion, no errors as you type, no refactoring: worse than A for C++ |
| C. Embed Monaco (VS Code's editor component) through a web view | Good text editing | A browser engine inside the editor; still no clangd unless we wire a language server to it; heavy |
| D. Put VS Code's window inside ours (reparenting the native window) | Looks like one window | Windows-only hacks, focus fights (the very problem in 2.1), breaks with VS Code updates |

**Recommendation: A**, made smooth:
- "Open script", "Go to method" and a click on an error all open the file at the line, reusing
  the existing editor window (`code -r -g file:line`; any editor, with a configurable command
  line).
- The editor can place itself and VS Code side by side on request.
- **later:** A small VS Code extension that talks to the editor both ways (a code lens on a class
  for "Open its scenes in Duality"; on save, "refresh registry").
- A built-in read-only view of a source file (for a quick look from a tooltip) is cheap and can
  come later.

### 5.11 Game types without a restart ("export variables")

**Your question:** can a new `DL_FIELD` show in the inspector without recompiling or relaunching
the editor?

- **Without compiling, no:** the property list comes from the compiled registry.
- **Without relaunching, yes.** The editor watches `source/`. When you save a file there, it runs
  the game's registry build in the background: it compiles only the changed game files (the
  engine objects are shared and already built) and runs dlscene `--registry`. It then reloads
  `registry.json` and refreshes the inspector in place.
- While the build runs, the inspector shows "updating". A compile error goes to Problems, and
  clicking it jumps to the code.
- Expect a few seconds per change: one or two game files and a link. To be measured.

**later:** If that's too slow, a source scanner can read `DL_TYPE(...)` lists and the member
declarations directly. That is instant but approximate, and gets replaced by the real registry
when the build finishes.

### 5.12 Built-in docs

- **v1 (eng 4):** A Docs panel: every node type with its description, properties, signals and
  methods, and its base classes linked. Searchable (`Ctrl+P` jumps to a type or a scene). Game
  types appear too, from their own comments.
- **v1:** It links to the walkthroughs in `docs/*.html` (physics, tile maps, scenes...) and opens
  them in the browser.
- **v1:** Tooltips everywhere use the same text (section 2.2).
- **later:** The walkthroughs inside the editor; examples per type.

### 5.13 Play, preview, export

- **v1:**
  - **Play on PC** (`F5`): build and launch the PC host on the start scene.
  - **Play this scene** (`F6`): the same, on the open scene.

  The game runs as its own process, muted if you choose, beside the editor. Saving a scene while
  it runs hot-reloads it (exists). The editor can tell the host directly on save instead of the
  host polling files. Saving a script rebuilds and restarts it in its scene, with "Restart on save"
  ticked (E11e, 2026-12-24).
- **v1:** **Play on DS:** build the ROM and launch melonDS on it. The emulator's path is set in
  editor settings; the DS or DSi mode follows the project.
  - "Play this scene" works the same way: the build passes a start scene override.
  - Other emulators (no$gba, DeSmuME) through the same configurable command line.
- **v1:** **Export:** a release `.nds`, with title, icon and banner from project settings, into a
  chosen folder.
- **later:** "Send to hardware": copy to an SD card, or wireless via a DSi homebrew loader that
  accepts uploads.

### 5.14 Debugging

- **v1:** **Output panel:** the game's log lines (the PC host's output), with errors and panics
  highlighted; clicking file:line opens the code.
- **v1:** **Problems panel:** converter errors, scene file errors, compile errors and
  configuration warnings, each with a link to where it is.
- **v1:** Debug options for Play on PC:
  - collision shapes (F2 today);
  - the budget overlay;
  - start paused;
  - window scale;
  - muted.
- **v1:** **Resource monitor** in the PC host (your idea; built before the editor, since it's
  useful on its own). `F4` opens a second window beside the game, with live panels:
  - **Sprites:** OAM entries per screen out of 128, and affine matrices out of 32. Each
    lists the node using it; clicking a row highlights the node in the game.
  - **VRAM:**
    - a map of the banks, showing which texture, font, tile set or the keyboard occupies which
      range;
    - free space and fragmentation;
    - the largest users first.
  - **Palettes:** which slots are used, by what.
  - **3D** (added 2026-12-17): polygons, vertices and the command list; each node's meshes drawn
    this frame (from `SceneStage::recordCallOwners`, matched to mesh surfaces); particle room
    and each Particles3D; sprites drawn as quads; 3D texture and palette memory as maps, with
    each span named from the books (`TextureMemory::texelSpans`, `Texture::quadUpload`,
    `textures_3d::holders`).
  - **Scene memory:** per scene and pool, used and free, broken down by node type (count and
    bytes); pools (ScenePool, signal connections, tweens) used out of capacity.
  - **Audio:** channels in use, the music playing, and the sound effects playing.
  - **Time:** PC microseconds per pass (process, physics, overlap, render) as a graph over
    frames. Plainly labelled as PC time: it says which pass grows, not whether the DS keeps
    60 fps (melonDS and the DS overlay answer that).
  - **A high-water mark** for every counter: the most this scene ever used, which is what decides
    whether it fits on the DS.

  When the editor launches the game, the same data streams to its Debugger panel (section 7).
  The counters come from the engine (allocators, pools, OAM), so they're exact, not estimates.
  **Built (3a'):** as described, with three changes. Audio shows the effects playing by the
  engine's clock (each until its length has passed), not hardware channels: the ARM9 can't ask
  the ARM7 which channels are busy. Scene memory per node type is in PC bytes (pointers are 8
  bytes there), so the totals are larger than on the DS; counts are exact. Clicking a VRAM run
  outlines every sprite using that texture. DS-exact sizes would need the DS build to write its
  `sizeof`s (later, with the editor's Debugger panel).
- **v1:** **Pause and step one frame.** The engine runs a fixed step, so this is exact. A "slow
  motion" option runs one frame in N.
- **later:** **Remote scene tree:** the running PC game sends its live tree and properties to the
  editor over a local socket. You inspect and edit them live, as Godot's "Remote" tab. The same
  link carries the budget meters over time, as a graph per frame.
- **later:** Breakpoints stay in VS Code (gdb, `.vscode/` exists). The editor's Play can start
  the debug build under the debugger.
- **later:** The DS side: melonDS has a GDB stub; a log channel from melonDS to the Output panel
  needs checking (no$gba-style debug output).

## 6. Later, beyond v1

- **Game code as a DLL** on the PC host and in the editor: code reloads without restarting the
  game, and "tool" types run in the editor (live previews of custom drawing). This needs care with
  self-registering types and static state.
- An animation editor: AnimatedSprite2D frames and timing, if Aseprite tags stop being enough.
- A Tween or cutscene timeline.
- Our own tile painter (5.9).
- Localisation tables. Sound effect tuning (volume, pitch) previewed live.

## 7. Architecture and tooling of the editor program

### 7.1 Toolkit

| Need | Choice | Why (alternatives) |
|---|---|---|
| Window, input, high-DPI, clipboard, cross-OS | **SDL3** (already used by the PC host) | One dependency for Windows, Linux and macOS. Qt is far heavier and LGPL; a web UI (Electron, Tauri) can't link the engine and would need IPC for everything |
| Widgets, docking | **Dear ImGui, docking branch**, a pinned release (1.92 or later: fonts that scale with DPI) | Decided in phase 3. Immediate mode suits a tool: panels redraw from the model each frame, so there's no view state to keep in sync |
| Drawing | **SDL_Renderer** (`imgui_impl_sdlrenderer3`) | 2D only. SDL picks Direct3D, Metal or OpenGL per OS. The PC host already draws this way. SDL_GPU would be overkill |
| File and folder dialogs | `SDL_ShowOpenFileDialog`, `SDL_ShowOpenFolderDialog` | The OS's own dialogs, no extra library |
| Builds, games, emulators | `SDL_CreateProcess` with pipes | Cross-OS process launching, with output captured into the Output panel and killable |
| Talking to the running game | The game process's stdin and stdout (the same pipes), one message per line | No sockets, no ports, no firewall prompts. The editor always launches the game, so the pipes are there. The PC host stays usable alone (no editor: messages are simply not read) |
| User settings, layout | `SDL_GetPrefPath` + ImGui's `.ini` | Per user, per OS, the correct folder |
| Open a web page or doc | `SDL_OpenURL` | |
| JSON | nlohmann (vendored) | Already used by the converters |
| Images, Aseprite, fonts | lodepng, cute_aseprite, the BDF reader (vendored) | The converters' code, reused for thumbnails and previews |
| Build of the editor | `make` (`editor.mk`), like everything else | The same toolchains: MSYS2 UCRT64 GCC on Windows, system g++ or clang on Linux and macOS |
| Tests | Unit tests (`tests/editor/`) + screenshots | Dear ImGui's test engine has a restrictive licence for commercial use; not needed for a tool this size |

### 7.2 Processes

```
 editor (one program, every game)
   |-- make ...            builds: game objects, registry.json, docs.json, ROM   (pipes -> Output)
   |-- game PC host        Play: the game + its resource monitor                  (pipes <-> Debugger)
   '-- melonDS             Play on DS                                              (pipes -> Output)
```

- **The editor never runs game code** in v1 (section 1). It links:
  - the engine (for its own node types, the loader, the renderer);
  - `platform/pc`'s display emulator;
  - `duality/asset_pipeline`' converters.
- **A game's art, maps and fonts are converted in memory by the editor** with those converters,
  as the PC host already does for scenes. That needs the converters to produce Textures at run
  time, not only generated `.cpp` (a small engine item).

### 7.3 Inside the editor

```
 panels / canvas  --(commands)-->  document  --(rebuild or patch)-->  preview SceneTree --> canvas
       ^                              |
       '-------- read each frame -----'      project: settings, builds, processes, file watching
```

- **The document** (`editor/document/`):
  - the open scene's data as plain C++ structs: nodes, properties, connections, instances,
    overrides;
  - read and written with the canonical JSON writer;
  - every change goes through a **command** (apply / revert), which is the undo history.

  Plain code with unit tests, and no ImGui.
- **The preview tree:** the real engine's `SceneTree` built from the document by the loader in
  editor mode (section 4.5).
  - A property edit is applied to the live node in place.
  - A structural edit (add, delete, reparent) rebuilds the tree. Scenes are small, so this is
    cheap.
  - The engine has globals (scene memory, VRAM, texture lists) and assumes one tree. **So the
    editor keeps one preview tree: the visible tab's.** Switching tabs rebuilds it.
- **The panels and the canvas** read the document each frame (immediate mode), and change it
  only through commands. They hold only view state (scroll position, what's folded).
- **The project** (`editor/project/`): the project file, the game's `registry.json` and
  `docs.json`, file watching, the background registry build, and launching processes.

### 7.4 Engine rules in the editor

- Editor code is PC-only. It uses `std::` containers, the heap and `float` freely: for view
  zoom, and for screen coordinates.
- **Values in the document stay engine values** (`fx12`, int pixels). A drag converts from screen
  floats to snapped engine values once, so what the editor saves is exactly what the DS loads.

### 7.5 Folders

- **`editor/`**, a new top-level layer. It depends on everything below it (core, platform/pc,
  render, nodes, tools); nothing depends on it.
  - `editor/app`: main, the window, docking, settings, commands, shortcuts, the theme.
  - `editor/document`: the scene document, commands and undo, canonical JSON.
  - `editor/canvas`: world and screens views, tools, `gizmos/`.
  - `editor/panels`: tree, inspector, signals, assets, output, problems, debugger, docs.
  - `editor/project`: the project file, builds, processes, file watching, registry and docs
    loading.
- One class per file. Names say what the thing holds.
- **Platform split:** `platform/pc` today is the host program (`main.cpp`, its window) plus
  parts the editor needs too (the display emulator, audio, scene files). The editor links only
  the parts, so the host's `main` and window move to their own files if they aren't already.
- Vendored: Dear ImGui (`third_party/imgui`, MIT) and the UI fonts (section 7.6), each with its
  licence and README.

### 7.6 Visual identity

See [editor-identity.html](editor-identity.html): palette, type, icons and a mock-up of the
window. Agreed 2026-11-26: logo D (two staggered screens, pink over cyan; to be revisited),
pink = top screen / focus / selection, cyan = bottom screen / hover / links.

## 8. Suggested order (sub-phases of phase 3)

| Step | Contents | Done when |
|---|---|---|
| 3a | Engine items 4.1, 4.2, 4.5, 4.7, 4.8; converters producing Textures at run time | Marker2D; polygons and project file round-trip; canonical writer; tests. **Done 2026-11-26** (archive/architecture.md, phase 3: comments kept, file order kept; DSi flag deferred) |
| 3a' | The PC host's resource monitor (5.14), Dear ImGui vendored and first used here | F4 in the platformer shows every counter, with high-water marks. **Done 2026-11-26** |
| 3a'' | Reference docs: the `///` convention, written for every engine type | dlscene reports no undocumented registered member in the engine. **Done 2026-11-26** (the engine's completeness is a test; dlscene warns about the game's) |
| 3b | Window, docking, project open, scene open and save (lossless), undo, command palette, focus model | Open the platformer, change nothing, save: no diff. **Done 2026-11-26** (archive/architecture.md, phase 3) |
| 3c | Canvas: world view and screens view, select, move, rotate, scale, snapping | Rearrange the platformer's coins and see them in the game. **Done 2026-11-26** (archive/architecture.md, phase 3: edits inside instances are overrides; textures drawn by game code show as placeholders; box select and rulers moved to 3d) |
| 3d | Scene tree, add node dialog, inspector (engine 4.3), instances and overrides | Build a scene from scratch without touching JSON. **Done 2026-11-26** (archive/architecture.md, phase 3: checked with real input on the platformer, a new scene with a sprite, a label and an instanced coin, saved and run in the PC host; known limitations listed there) |
| 3e | Collision shape editing, gizmos | Draw a polygon platform; the walker stands on it. **Done 2026-11-26** (archive/architecture.md, phase 3; Label/Control resize, camera limit handles, Parallax2D and AudioStreamPlayer gizmos left, listed in the editor's known limitations) |
| 3f | Signals panel, attach script, external code editor, registry rebuild on save | Add a field to Walker in code; edit it in the inspector without a restart |
| 3g | Assets panel, input map editor, project settings | Import a new sprite and place it |
| 3h | Play on PC and DS, export, Output and Problems panels, debug options, pause and step | F5 and the DS button both work from the editor |
| 3i | Docs extraction (4.4), Docs panel, tooltips throughout, configuration warnings (4.6) | Every inspector row has a tooltip |
| later | Remote tree, game DLL, our own tile painter, animation editor | — |

## 9. Decisions to make

Each has a recommendation in the text:

1. Modulate: palette, blend and brightness instead of an RGBA tint (4.9).
2. Code editor: external, well integrated (5.10).
3. Field updates: a background registry build, no scanner yet (5.11).
4. Maps: stay in Tiled for v1 (5.9).
5. A project file read by the Makefile (4.7).
6. Canonical scene JSON: hand-written files get reformatted once (4.8).
7. The editor runs no game code in v1 (1).
8. Method stubs are copied, not inserted, in v1 (5.7).

## 10. Interface tidy-up (agreed 2026-12-09)

One step per session. Status: U1, U2 and U4 built, waiting to be seen in the editor; U3 done (seen 2026-12-09).

| Step | Contents | Done when |
|---|---|---|
| U1 | Tooltip padding as one setting: a marked change in vendored ImGui, `BeginTooltipEx` uses `style.TooltipPadding`, set in `applyScale`. Covers drag previews and ImGui's own tooltips. Same session: the close button's cross redrawn (an odd size, so the arms share a centre pixel; large enough to read) | Every tooltip, drag preview included, has the tight padding; `editor_tooltip.h` removed (ImGui's own calls everywhere) |
| U2 | Spacing in one place: `editor/widgets/editor_metrics.h` (tooltip, popup and menu padding, gap inside a group, gap between groups), scaled with the UI, on the 4 px grid. A test fails on a bare number in `PushStyleVar(...Padding)` or `SameLine(0, N)` | No spacing number outside `editor_metrics.h`; 150% scale looks the same as 100%, only larger |
| U3 | The canvas's top bar: World / Screens / 3D / Source as a tab strip; under it only what the view uses (tools, then Lock / Group after a separator, snapping on the right); Screens shows only "Beside" (no tools, Lock / Group or Scene); layout and plan in one **Scene** button labelled with the layout only ("Both screens"; the two joined read as clutter), shown in World and 3D (in 3D the layout picks the screen the 3D picture goes to), its popup offering "Use the project's plan" / "This scene's own plan" and showing the project's read-only | The bar fits at the editor's minimum canvas width; no control shows in a view it doesn't affect |
| U4 | Short tooltips: the first sentence and the shortcut. Longer help moves to the docs F1 opens, the toolbar first | No toolbar tooltip longer than two lines |

## 11. Project list and new games (agreed 2026-12-12)

Replaces 5.1's "Recent projects" and "New game from a template". One step per session. Status: P1
built (2026-12-12), waiting to be seen in the editor. P2 built (2026-12-12): a new game builds and runs
from a terminal (checked: ROM, PC host); the dialog waits to be seen. P3 built (2026-12-12): tests and
the editor build pass; waits to be seen in the editor. A game with no scenes now builds and
runs with empty screens (agreed 2026-12-12), so a new game needs no starter scene. P4 built
(2026-12-12): tests pass, and the wizard renamed on disk builds and plays the same; the rename
from the FileSystem panel with scenes open waits to be seen in the editor.

Decisions:
- **The list is a view in the editor's own window**, shown at launch and when no project is open; File >
  Project list... returns to it (after the unsaved-scenes check). An editor setting, "Start in the project
  list", on by default, can open the last project instead. `tools\editor.cmd FOLDER` still opens FOLDER.
- **New games find the engine per user.** Builds from the editor already pass its own engine folder
  (`editor/project/builds/build_command.h`). For `build` / `run` typed in a terminal, the new game's
  `build.cmd` / `run.cmd` read the engine folder the editor records in its per-user settings folder
  (SDL_GetPrefPath), not a path written into the game.
- **New games start empty**: no template choice. The first scene is made in the editor (P3).
- **A rename reaches open scenes** (P4, agreed 2026-12-12): each open scene takes it in memory as an
  undoable edit (its tab shows unsaved changes, its file is left alone); renaming an open scene's own
  file moves its tab. **A move that would leave an asset without a name is refused** (art out of
  `art/`, a scene into a subfolder of `scenes/`), with the reason in Output. Game code is still only
  listed, never edited.

| Step | Contents | Done when |
|---|---|---|
| P1 | The list. A row: the game's icon (project.json `icon`, else duality's default, at 32x32), title, folder, DS or DSi, last opened; a missing folder greyed. Filter box; sort by last opened, name or folder. Favourites (a star, kept at the top) and tags (filter by tag), both in the editor's settings. Actions: Open (double-click), Rename (project.json `title`), Duplicate (copies the folder without `build/`), Show in Explorer, Remove (from the list only), Remove missing. **Scan folders**: a list in the settings, Add / Remove / Rescan; a scan walks them for `project.json` files that are duality projects (skipping `build/`), at the list's opening and on Rescan; a removed game stays removed until scanned in again by hand. The recent-projects list moves into this one | Every example and the launcher appear after adding `code-repo/dsbrew` as a scan folder; removing one leaves its files |
| P2 | Create: name and parent folder; writes `project.json` (name, title, no start scene yet), `input.json` (the default actions), duality's default `icon.bmp` copied in (the user edits it), `source/`, `scenes/`, `Makefile`, `build.cmd`, `run.cmd`; then opens it. The per-user engine folder record above | A new game outside the engine's folder builds and runs from the editor and from a terminal |
| P3 | An unsaved scene, Godot's way. A new tab "[empty]" with no file; the scene panel offers its root: 2D scene (Node2D), 3D scene (Node3D), User interface (Control), Other node (the add-node dialog). Ctrl+S on it asks the file name (Save as). Play with an unsaved scene asks the name first; Play in a game with no start scene asks to use the current one. A new game opens with one such tab. New scene (Ctrl+N) opens one instead of asking a name first | A new game gets its first scene and runs without touching a file by hand |
| P4 | Rename and move reach every reference the editor can read (5.1's "later" item). Besides the scene files it updates today: open scenes (in memory, undoable); project.json's `startScene` / `startSceneOther`; material files' `albedoTexture`; materials as a file kind (`materialOverride` follows a material's rename); a model's instances, and its `NAME/...` meshes, materials and images wherever scenes and materials name them, its `materials/NAME/` folder moved with it. An `.import.json` moves with its file. A move that leaves an asset nameless is refused | Renaming the wizard's `sky` model, its texture and the start scene, with the scenes open, leaves the game building and running unchanged |

## 12. Known limitations (kept current)

Moved here from archive/architecture.md on 2026-12-22. Remove an entry when it is fixed.

- *Behaviour:*
  - A ScrollContainer clips in the canvas as in the game: items outside its box are not drawn, and
    are edited by setting its `scroll` in the inspector or picking them in the scene tree.
  - The preview uses the game's scene and frame memory but the default for every other engine
    limit: a scene past a raised count (more Labels than the default) stops in the preview with
    the limit's message, and Labels are cut at the default length.
  - A material (`materials/*.material.json`) is edited in the Inspector while its file is selected in
    FileSystem. Its undo is its own, kept until another file is selected, and has no preview besides the
    scene's meshes that use it. A material inside a model is edited by adding a file of its name
    (`materials/MODEL/NAME.material.json`).
  - In the 3D view several selected nodes turn and scale each about its own origin (no shared pivot), and a
    box takes only what shows in it, not what is hidden behind. A scene (not a model)
    dropped into the 3D view gets a 3D position even if its root is 2D (the converter then
    reports it: undo). A camera's or light's own settings (fov, size) have no handles: use the
    inspector. The 3D view draws on the CPU at the canvas's size,
    redrawn only when something changes; a very large canvas over a heavy scene may still lag
    while orbiting. 2D nodes don't show in it (use World or Screens), and a raw-commands scene
    (`tree()->geometry()` in `ready()`) shows nothing there, as no game code runs in the editor.
  - The scene shown beside a one-screen scene (Screens view) is loaded when the tab becomes
    active or the layout or choice changes: edits to it in another tab show after switching
    back. The World view shows a one-screen scene alone (the two scenes are separate worlds).
  - NodeRef values follow a rename or a move of the node they name within their own scene file. The
    tracks of a keyframe animation file don't, nor do paths in other scenes that reach into this one
    through an instance, nor NodeRefs of a script class the types update hasn't compiled yet.
  - Nodes added inside an instance (3D-14 part 2): Paste and the canvas's drops put a node under
    the instance itself, not under the selected node inside it (Add Node, Instance Scene and the
    tree's drops do place it there). Only a node of the instance's own scene can take added
    nodes, not one inside an instance nested in it. If the instanced scene later gets a node of
    the same name at that place, the converter reports the clash.
  - Animations play in the canvas only from the Inspector's Play button (one player at a time);
    `autoplay` doesn't animate the editor's view.
  - The colour picker's popup writes on every change, so dragging through colours makes one undo
    step per distinct DS colour. The inline fields make one step per drag.
  - A scene changed outside the editor reloads in its tab only if the tab has no unsaved changes
    (otherwise Output says so, and saving writes over the outside change). Files are compared
    once a second.
  - A map's scene can't be opened in the editor, because it is made from its file in `maps/`
    (edit that in Tiled).
  - Textures that game code draws itself show as placeholders on the canvas.
  - While the game's assets convert (a worker thread; a first open without the build's 3D texture
    cache takes up to a minute), the canvas shows a notice on a first load, or the old preview on a
    reload: edits show once the conversion ends. Closing the editor then waits for the file being
    converted (a model can take several seconds); another game opened meanwhile starts converting
    after it. A model selected in FileSystem
    converts on the user interface thread, beside the worker.
  - Changing an engine doc tag (`/// @range` ...) reaches a game's `docs.json` only when that
    game is rebuilt.
  - NodePath lists sort by name as text, so `Coin_10` comes before `Coin_2`.
  - A scene file not yet in the canonical layout (the examples' hand-wrapped ones) is
    rewrapped on its first save, so that diff shows layout lines too. `dlscene --format`
    over the examples would make later diffs minimal.
  - The registry refresh watches `source/` only (not other SOURCEDIRS a Makefile may set),
    and a build error is shown as text in Output: there is no Problems panel or jump to the
    line yet.
  - The canvas draws every sprite in its texture's own colours, or as a placeholder. A game that
    sets sprite palettes in code (the platformer's `World::ready`) can look right in the editor
    but black in a scene without that code.
  - A scene opens at 100% zoom, framed on the screens rather than on what's in it. A 16-pixel
    sprite is small there, and while selected, its outline covers it.
  - A body with only a shape has no selection rectangle; its bright shape and handles show
    that it is selected. Shape handles snap in the world (grid, then whole pixels in the
    node's space), which for a turned node isn't its own grid.
  - The selection outline is pink, as are the placeholder sprites, so it is hard to see on them.
  - Attach script works on a node with a type of its own: not on an instance, nor on a node
    inside one (that needs a type override on an instance, which scene files don't have yet).
    The base is typed, not picked from a list.
  - Scripts are read by a text scanner, not a compiler: members made by a macro aren't seen; a
    script inside a namespace needs a hand-written `DL_TYPE` (the build warns); overloaded
    methods aren't connectable. Two scripts that use each other need a `.cpp` for the methods
    that do.
  - A class name is checked against C++ keywords and registered types only. A clash with
    another engine name (`Texture`, `Canvas`) passes, and the compile error shows in Output.
  - A class whose files were deleted while the editor was closed stays in the registry, and its
    name counts as taken, until the next build.
  - VS Code's `-r` opens the file in the most recently used VS Code window, which may be
    another project's.
  - Open script is offered for game types only, not the engine's.
  - The tree's eye (show / hide) is on a scene's own nodes only, not on instances or their
    insides: those need the instanced scene's values (the inspector has them).
  - The inspector can't play music (tracker modules need Maxmod, which the editor doesn't
    link); a map's preview doesn't animate its tiles; a tile set (.tsj) has no preview.
  - Renaming or moving an asset doesn't change game code (Output lists the source files that
    quote the old name), nor the scenes that name a particle effect (Particles3D's `effect` is a
    String property). An open scene's own file can't be deleted. The start
    scene is marked only in its tooltip. An inspector asset field cuts a long name at its right end
    ("characters/robot_anim" can read "characters/robot").
  - Files dropped from the file manager always import, wherever they land: a texture dropped
    on the canvas doesn't also make a Sprite2D (drag it again from the FileSystem panel). An
    imported file that clashes with a different one gets "_2" rather than replacing it (no
    re-import of a changed file yet). A map's references that leave its folder aren't copied
    (Output says which), and its other references keep their names, unsanitised.
  - Project Settings reads project.json and input.json when it opens, so a change made in a text
    editor while it is open is overwritten by its next save. Comments inside a file's braces are
    lost when it saves (those before the opening brace are kept). Renaming an action doesn't
    rename it in game code, and the editor doesn't check that the actions code asks for exist
    (the game panics at run time with the list). Not yet as the plan has them: the icon has no
    preview at DS size; buttons are
    toggled, not captured by pressing one; and these edits have no undo history.
  - Problems reads the build's text: a message GCC spreads over several lines (a template's
    "required from here" chain) shows its first line only, and a linker error ("undefined
    reference") has no file to open. Play's debug options apply to the PC host only (melonDS
    has its own settings). Export copies the same ROM Play builds (the DS build has no separate
    release flags). Pause stops the resource monitor's window too, until the game runs again.
    Stop during a build ends the whole build (taskkill /T on
    Windows), which can leave a half-written object file that make rebuilds next time. A save
    of a source file during Play's build waits to update the game's types until it ends.
    Quitting the editor ends a game it started.
  - The Signals panel connects a scene's own nodes only (not nodes inside an instance; connect
    those in the instance's scene). Connect by choosing the target in a list, not by dragging
    onto the tree. A new method is a stub to paste: the editor doesn't edit source files, as
    the plan recommends. "code" opens the target class at its declaration, not at the method
    (the registry has no method lines).
  - Configuration warnings judge the scene's values: one that game code sets in `ready()` (a
    sprite's texture) still counts as missing, as the editor doesn't run game code. Game types
    can't add rules of their own yet, and dlscene doesn't print them (the editor shows them).
  - The Docs panel shows a type's own members on its page (its bases' are on theirs, one click
    away), and has no search across members yet; Ctrl+P doesn't jump to a type.
  - The Source tab is read-only (Copy takes the text); there is no find in it yet.
  - The rulers have no guides to drag out of them (Godot's). Camera2D limit handles move only
    limits that are set (an unset one is typed first). Parallax2D's children show unscrolled in
    the world view (scrolled in the Screens view). Side by side moves VS Code only on Windows.
  - With several nodes selected, the inspector shows the main one's values (Godot shows the
    shared properties, blank where they differ); 2D rotate and scale handles, gizmos, Save branch,
    Change type and Attach script act on the main one only. A box selects images and labels,
    not shapes without a sprite (bodies), nor nodes inside a closed instance.
  - At UI scales whose display scale isn't whole (125 % on a 175 % display), icons are drawn
    at the nearest whole pixel multiple, so they are a little small or large next to the text.
- *Not built yet (editor-plan.md lists them as v1):*
  - Play on hardware (DSi over Wi-Fi), the rest of step 3h. Design 2026-12-05 in
    docs/learning/remote-run.html: our own link (dslink is one way), DSi mode WPA2-Personal via dswifi 2.x
    (eduroam is WPA2-Enterprise: use the PC's Mobile Hotspot with the PC on eduroam's 2.4 GHz
    network, which the hotspot then shares), debug
    builds only, `.part` + rename on the SD card, no NAND writes; steps R0 (Wi-Fi probe) to R5;
    R0 done; R1 done (`remote_run/receiver` = dlrun.nds, `remote_run/sender.cpp` + `tools/dlsend`, messages
    in `remote_run/protocol.h`); R2 done (2026-12-05, works on the DSi): a received build starts through the loader TWiLight
    leaves in RAM (`duality/platform/nds/remote/resident_loader.h`: its header is pointed at
    run.nds, then exit). The usual loader, devkitPro's nds-bootloader, is GPL-2.0+ and duality is
    MIT, so none is copied in; only its header layout is followed. R3 works on the DSi
    (2026-12-05): `build DEBUG=1` makes a DS debug build (`DL_LINK`, `build/ds-debug/`, ARM7
    `arm7_dswifi_maxmod`) carrying the link; the DSi's end lives in the engine,
    `duality/platform/nds/remote/` (dlrun compiles the same files), hooked in at
    `platform::init`, the frame wait (yields to the Wi-Fi thread), `core::panic` and
    `debug::setLineSink`; Watch streams Log/Panic/Frames to `remote_run/dsi_watcher` (dlsend
    `--watch`, the editor's Project > Watch the DSi into Output and Problems); quitting a debug
    build returns to dlrun (`--return-to=` argument; L+R+START+SELECT, which the stock ARM7
    program watches; libnds 2.0 answers the ARM7's reset request on its FIFO thread; the
    power button doesn't reach a debug build yet, docs/learning/remote-run.html "Known limitations");
    R3b works on the DSi (2026-12-05): dlrun is a duality project (`remote_run/receiver`,
    a scene and a script, art from `make_art.py`); its project.json's `"link": "receiver"` gives
    every build the link plus `DL_RECEIVER` (own path from argv[0], loader pointed at the menu);
    the script reads `platform/dsi_link.h` (written by the link once a frame; made-up values on
    the PC host) and asks it to run or quit; a build arrives over many frames (12 ms each in
    dlrun, `RomReceiver::step`), debug games still take it in one go;
  - dragging a scene or texture from an Assets panel (there is no Assets panel yet);
- *Docs:* the examples' game types other than the platformer's have no `///` docs. Their
  builds print one summary warning.
