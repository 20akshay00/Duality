# Duality architecture

Duality is a small, DS-specific 2D and 3D engine with Godot's shape: a node tree, scenes, `ready()` / `process()`.
(It started inside the `crossfire` game repository and was split out; the history is shared.)
This document records the decisions so far. Details are expected to change as each piece gets built;
update this file when they do.

## Goals and non-goals

**Goals**
- DS-specific engine with a Godot-like model (node tree, scenes, lifecycle callbacks).
- Fast iteration: scene editor, PC development host with hot reload, emulator as ground truth.
- Hardware details hidden from game code, but owned explicitly by the engine.
- No heap allocation during gameplay; every hardware and memory budget is visible.
- Everything below the renderer is replaceable, so a native 3DS backend stays possible.

**Non-goals:** shaders, a scripting language (games are C++, one header per script), being a generic
cross-platform engine. The platform interface is shaped like the DS, not like a generic graphics API.

## Layers

```
duality/                   (repository)
  duality/                 the engine code; includes are written "duality/..."
    app.h/.cpp             the frame loop (app::run(scene) / app::run(root))        shared everywhere
    core/                  depends on nothing else in the engine; shared everywhere:
                           assert, debug (interface), hash, color, random; tests.cpp (compile-time tests)
      math/                Fixed, Vector2, Transform2D, trig (own sine table), easing curves,
                           scalar (floorDiv, squared, pow2Fx), geometry (circles),
                           intrinsics.h (hardware divider/sqrt on DS, plain C++ elsewhere)
      memory/              BumpAllocator, BlockAllocator
      input/               buttons and stylus, platform-neutral queries; input actions (ui_*, input.json)
    platform/              (below)
    render/                knows no nodes; per console. Subfolders, lowest first:
      text/                Font, label text (a TextBox -> tiles), debug text, keyboard art
      textures/            Texture and its 3D form, sprite and bitmap palettes, screen plan changes
      2d/                  bitmap sprites, tints, tile sets and maps, screen effects, window masks
      3d/                  Mesh, skeletons and animation, materials, fog, sprite quads
    audio/                 audio:: (effects, music, jingles) over the platform's Maxmod
    nodes/                 everything built on Node: one layer (its parts refer to each other)
      object/              what a node is: Node, the registry (DL_TYPE ...), Signal, NodeRef
      tree/                running the tree: SceneTree, SceneStage, ScenePool, Tween, Timer, transitions
      servers/             the passes that walk the node types: the Renderer (draw pass:
                           nodes -> DisplayState) and its 3D twin, PhysicsServer (overlap pass, queries)
                           and its 3D twin, GuiInput (focus and taps)
      io/                  scene files: SceneData, the binary format, the loader
      2d/                  node types: Node2D, Sprite2D, AnimatedSprite2D, Background2D, Label,
                           CollisionObject2D / Area2D
      audio/               AudioStreamPlayer
      gui/                 node types: Control, Button
    save/                  save data: DL_SAVE structs, the file format, store and recovery (over platform
                           file calls); knows no nodes
    tools/                 PC-only build tooling, never in the ROM: SceneWriter, scene, art, font, sound and
                           input-map converters
    platform/
      platform.h           the interface the engine calls
      nds/                 DS implementation: main(), input, VBlank, crash screen   per platform
      pc/                  PC host: SDL3 window, keyboard/mouse, 59.83 Hz timer, main()   per platform
                           DisplayEmulator: SDL-free copy of the DS display (tested)
  examples/
    node_tree/             a scene file + a Demo node type: transforms, visibility, matrix sharing
  tests/                   run-time unit tests, compiled and run on the PC (tools/test.cmd), in
                           folders like the engine's (core/, nodes/, render/, platform/, audio/, tools/)
  duality.mk               the whole build; games include it
  tools/                   build.cmd / run.cmd (native Windows BlocksDS), test.cmd / test.mk,
                           default icon; dlscene/ (the converter program, built per game)
  fonts/                   the engine's fonts (NAME.font.json: a BDF file and a style), in every game
  third_party/             vendored code with licences: nlohmann/json (PC tools only), font8x8 (debug text),
                           Ark Pixel (BDF, read by the font converter)
  docs/                    this file, cpp-reference.html, walkthroughs (ds-video.html, scenes.html)
  editor/                  (phase 3) ImGui editor
```

**How files are placed (decided 2026-11-25).** Top-level folders are layers, and a layer uses
only the layers below it: core -> platform -> render / audio / save -> nodes -> the game (tools/ beside,
PC only). `core/` uses nothing else in the engine; `render/` and `audio/` know no nodes (the
Renderer in nodes/servers/ reads the tree and hands render/ plain data: a Label passes a
`label_text::TextBox`). Within a layer, subfolders are roles, by the question a file answers:
in `nodes/`, what a node is (object/), running the tree (tree/), the passes that do a domain's
work over the node types (servers/), scene files (io/), and the node types by domain (2d/, 3d/,
audio/, gui/). "Scene" means a scene file, as in Godot. General-purpose
maths goes in `core/math/`, never in the file that first needs it. Game code never includes
`platform/`. The PC host's tooling that reads the tree (resource monitor, scene-file reloading, F2
shapes) lives in `pc_tools/`, above the nodes; `platform/pc/` calls it through
`pc_tool_hooks.h`, which the PC `main.cpp` fills in. Engine macros use the `DL_` prefix.

**Servers read the nodes (decided 2026-12-21).** Duality's servers walk the tree and read the node
types' own fields each frame, so `nodes/servers/` sits above the node types and includes them.
Godot's servers sit below its scene layer and know no nodes: each node pushes its state into its
server through a handle (`RID`), so the server can run on another thread and be swapped for another
implementation. That push keeps a second copy of every body's and sprite's state, which the DS's
4 MB of RAM can't spare, and Duality needs neither threads nor swappable servers. The cost is that
`nodes/` has no order between its subfolders: the node types' `.cpp` files and three headers
(`ray_cast2d.h`, `ray_cast3d.h`, `animation_player.h`) include `tree/` and `servers/`, and
`scene_tree.h` includes the physics servers, which include the node headers.

## Using duality from a game

Games live in their own repositories next to this one (e.g. `dsbrew/crossfire` beside
`dsbrew/duality`). A game's settings are in `project.json` (step 3a; the editor edits it):

```json
{ "name": "mygame", "title": "My Game", "subtitle": "", "author": "", "startScene": "level1",
  "icon": "icon.bmp", "collisionLayers": ["world", "player"] }
```

and its Makefile is two lines (`DUALITY ?= ../duality`, `include $(DUALITY)/duality.mk`; the editor
overrides DUALITY with its own engine folder, `editor/project/builds/build_command.h`, so a game folder can live anywhere).
`dlproject` (`tools/dlproject/`, built once into `duality/build/tools/`) turns `project.json` into
`build/project.mk`, which `duality.mk` includes; make rebuilds it when `project.json` changes and
starts again. Settings on make's command line still win (`build START_SCENE=level3`). A Makefile
without a `project.json` can still set `NAME`, `GAME_TITLE`, ... itself.

A game is `source/` (node types, textures) and `scenes/*.scene.json`; it has no `main()` (the
engine's, in `platform/nds/main.cpp`, runs `START_SCENE`). `build START_SCENE=level3` starts
elsewhere for one build; so does `run level3` (`run desmume level3` for DeSmuME).

`duality.mk` compiles the game's `source/` into `build/game/` and links it with the engine's
objects, which are shared between games: compiled once per platform and set of compiler flags into
`duality/build/engine/` (`ds-*`, `host-*`, `pc-*`, the suffix a hash of the flags, so a game with
its own `DEFINES` gets its own copy; a folder no build has used for 14 days, `ENGINE_KEEP_DAYS`,
is removed by the next build; `build clean-engine` removes them all). Per-game values the engine
needs are generated files, not flags (`build/game_name.cpp`: `platform::gameName`). `build.cmd`
runs `make -j` on every core. (Until 2026-11-26 every example compiled the whole engine itself,
three times: a header change cost fifteen engine builds across five examples.) Before that it builds `build/host/dlscene.exe`
(the converter: the engine minus `platform/nds`, the game's sources and `tools/dlscene`, with the
PC compiler) and runs it once per kind of asset (art, sounds, maps, scenes and so on), each only when
the files it reads changed (`converterInputs` in `duality.mk`; until 2026-12-19 they all ran on every
build, 36 s for the showcase with nothing changed). The scene run checks and converts every scene into
`build/scenes.cpp` (rewritten only when it changes, so other files don't recompile) and writes `build/registry.json` for the editor. The shared engine is deliberately not a static
library (`.a`) but object files: the linker drops unreferenced object files from static libraries, which would silently
remove self-registering code such as node types in the registry. Each project has small
`build.cmd` / `run.cmd` files that call `duality/asset_pipeline/`.

A git submodule (pinning an engine version per game) is possible later, once versioning matters
more than editing engine and game together.

## Testing

Two layers:

1. **Compile-time tests**: `static_assert`s in `duality/core/tests.cpp`, evaluated by the compiler
   on every build (DS and PC). Only for code that can run at compile time.
2. **Run-time tests on the PC**: `tests/*.cpp`, built with an ordinary PC compiler
   (`g++` from the environment: on Windows MSYS2's UCRT64 GCC 16, set up by `tools\test.cmd`;
   override with `HOST_CXX`), built incrementally by `tools/test.mk`, and run natively.
   Self-registering `TEST(name)` functions, `CHECK(cond)`, and `CHECK_PANICS(statement)`; in the
   PC build `DL_ASSERT` throws instead of halting, so expected panics are testable.

**The tripwire:** the PC test build compiles every engine source except `duality/platform/nds/`.
So engine code outside `platform/` must never include `<nds.h>` (or any libnds header); if it
does, the test build fails. `core/math/scalar/intrinsics.h` is the one exception inside `core/`: it picks
the DS hardware divider and square root unit with `#if defined(__NDS__)`, and plain C++ otherwise.

Because all gameplay maths is integer maths, and sine/cosine come from our own compile-time table
(not libnds' `sinLerp`), the PC and the DS compute bit-identical results. PC tests are therefore
exact predictions of DS behaviour, except for what only hardware has: timing, VRAM, and the rules
below.

Visual results are checked in melonDS (and occasionally on real hardware).

## Hardware rules

Bugs in this class pass every emulator run, because melonDS does not emulate the behaviour:

- **DMA and the ARM9 data cache.** DMA reads RAM directly and does not see the CPU's data cache.
  Before a DMA copy from memory the CPU has written (procedurally generated tiles, palettes,
  anything built at run time), call `DC_FlushRange(src, length)`. melonDS does not emulate the
  cache, so the bug only shows on real hardware (as garbage graphics). The engine keeps all VRAM
  uploads in one function that always flushes. Const data the CPU never wrote is safe.
- **No 8-bit writes to VRAM.** VRAM ignores (or duplicates) single-byte writes; build pixel data in
  RAM, then copy it with 16/32-bit writes or (flushed) DMA.

Lessons from [blimp-chicken-ds](https://github.com/My-name-is-TJ/blimp-chicken-ds), whose DMA
bug shipped to a DSi before it was caught.

## Core types

- `Fixed<F>`: value x stored as the int32 round(x * 2^F). Aliases `fx12` (20.12, general use)
  and `fx8` (24.8, affine matrix entries). All gameplay maths is integer maths, so it is
  deterministic and bit-identical across platforms. Done: `duality/core/math/scalar/fixed.h`.
- `Vector2`: two `fx12` with the usual operators; lengths via the hardware square root unit.
- Angles: `int` binary radians, 32768 = one full turn (wrapping is free). `sinFx` / `cosFx`
  from our own 257-entry quarter-wave table built at compile time (linear interpolation; within
  one fx12 step of exact everywhere, tested), so they also work in `static_assert`.
- `Transform2D`: 2x2 `fx12` matrix plus translation; composition, construction from
  position/rotation/scale, applying to points. A flip is a negative scale.

## Nodes

```cpp
class Node {
    Node *parent, *firstChild, *lastChild, *prevSibling, *nextSibling;
    virtual void onEnterTree(); // every time it enters the tree; parents before children
    virtual void ready();       // once, after the node and its children have entered the tree
    virtual void process();     // every frame, parents before children
    virtual void onExitTree();  // every time it leaves the tree; children before parents
    void addChild(Node&);  void removeChild(Node&);  void removeFromParent();
    void queueFree();           // (later) deferred to the end of the frame
    /* children(): range for `for (Node& c : node.children())` */
};
class Node2D : public Node { Vector2 position; int rotation; Vector2 scale{1, 1}; bool visible = true;
                             const Transform2D& globalTransform() const;
                             bool isVisibleInTree() const; };
class Sprite2D : public Node2D { int z = 0; int frame = 0; setTexture(Texture*); setScreens(Screens); };
class AnimatedSprite2D : public Sprite2D { animation; bool playing, loop; fx12 speed; finished; play(); stop(); };
class Background2D : public Node2D { ImageLayer layer; setTexture(Texture*); setScreens(Screens); }; // position = top-left
```

- **Tree storage:** first-child / next-sibling links stored inside each node ("intrusive").
  A node's children are the doubly linked list starting at `firstChild`. Constant memory per node
  (5 pointers) regardless of child count; adding and removing children never allocates and is O(1).
- **Order within a frame:** `process()` over the whole tree in pre-order; then global transforms;
  then deferred frees.
- **Changing the tree during `process()`:** the tree first snapshots every node (pre-order) into
  frame memory, then processes the snapshot. Nodes added during the frame start next frame;
  nodes removed during the frame are skipped. So `addChild` / `removeChild` are safe anywhere.
- **Ownership:** a node never owns its children's memory. Destroying a node unlinks it and its
  children. `queueFree()` arrives together with pools and scene memory, when nodes can actually
  be freed; until then nodes are members of their parents (step 1b).
- **Visibility** lives on `Node2D` and is inherited (hiding a node hides its subtree). It only affects
  drawing; hidden nodes still run `process()`, as in Godot.
- **Pivots:** hardware sprites rotate about their centre; for any other pivot, place the sprite
  under an intermediate `Node2D`.
- **Rule:** nodes describe *what* to draw. Hardware concepts (OAM slots, priority bits,
  double size, palette slots) never appear on nodes.
- **Groups** (G5): `addToGroup("burnable")`, `isInGroup`, a scene file's `"groups": ["burnable"]`;
  `tree()->forEachInGroup("burnable", visit)` or `nodesInGroup(name, out, capacity)` find the
  members in this tree, in the order they joined. Names are hashed; memberships live in one fixed
  table (`nodes/object/group_memberships.h`, 128 pairs, an engine limit), a full one panics.
  A node keeps its groups across leaving and re-entering the tree; freeing it drops them. An
  instance's root is in its scene's groups and the instance entry's own.
- **Type checks without RTTI** (the DS build disables it): `node.as<Sprite2D>()` returns the node
  if it is a `Sprite2D` (or derived), else `nullptr`, via the type registry (see below).
- **Destructors and overrides:** a base-class destructor can't call a subclass's override, so a
  subclass with cleanup to do on leaving the tree (e.g. `Sprite2D` releasing its texture) also
  does it in its own destructor.
- **Later:** `CollisionShape2D` (rectangles and circles, fixed point), `Area2D`, `Camera2D`,
  text, tilemaps.

## Type registry and properties

> **Step 1d design (agreed 2026-11-23; 1d-1, 1d-2 and 1d-3 done):** [scenes.html](learning/scenes.html) walks through
> the registry, the scene file and binary formats, the loader and scene memory, `getNode<T>`, the
> build, and scene changes. Decisions:
>
> - **Converter:** a PC program compiled from the engine's platform-neutral code plus the game's
>   sources (so it shares the game's registry), run by `build` before the DS compile. It validates
>   `scenes/*.scene.json` and writes the binaries into a generated `.cpp` that goes into the ROM.
>   It also writes `registry.json` for the editor.
> - **JSON** only in PC tools, via nlohmann/json (vendored in `third_party/`, credited in README).
>   Scene files have Godot's .tscn shape in JSON syntax: `{ "nodes": [ { "name", "type", "parent",
>   "props" }, ... ] }`, a flat list; the first node is the root, `"."` is the root, other parents
>   are paths from the root and appear earlier; non-default properties only. (Not .tscn syntax:
>   it writes value types because Godot has a dynamic `Variant`; our registry is a complete schema.)
> - **IDs** are constexpr 32-bit FNV-1a hashes of type, property and texture names.
> - **Binary format:** header, name strings, node records in pre-order with parent indices; read
>   with memcpy (fields sit at any address; the ARM9 silently misreads unaligned 32-bit loads).
> - **Finding nodes:** names + `getNode<T>("a/b")` with `as<T>()` type checks via the registry
>   (replacing `asSprite2D`); Godot-style `NodeRef<T>` properties, filled in before `ready()`, as sugar.
> - **Scene memory** 64 KB by default, per game overridable; the size check runs at load time
>   (DS and PC sizes differ: `Sprite2D` is 100 B vs 144 B).
> - **The engine owns `main()`**; a game sets `START_SCENE` in its Makefile, `run <scene>` overrides it.
> - Work order: 1d-1 registry, properties, `as<T>`, names; 1d-2 binary format, loader, scene memory,
>   `changeScene`, `NodeRef`; 1d-3 converter, build integration, `START_SCENE`, demo from JSON.

**Done in 1d-1** (`nodes/object/registry.h`, `core/hash.h`). C++ has no runtime reflection, but scenes
are runtime data: the loader receives `"Bow"` and must construct a `Bow`, then set its `"arrows"`.
So each node class registers a `TypeInfo` (name, ID, base, `sizeof`, placement constructor,
properties):

```cpp
class Bow : public Node2D { DL_NODE(Bow, Node2D)  public: int arrows = 10; ... };   // bow.h
DL_TYPE(Bow, DL_FIELD(arrows), DL_ACCESSOR(draw, draw, setDraw));                   // bow.cpp
```

- **Properties** are typed get/set function pairs generated from member pointers; the type is
  deduced (`int` Int, `bool` Bool, `fx12`, `Vector2`, `Texture*`, enums declared with `DL_ENUM`);
  `DL_ANGLE` marks an int as an angle. `DL_ACCESSOR` goes through a setter, so side effects
  (texture reference counting) are the same for loaded and coded values. `DL_NODE` befriends the
  entry, so private members can be properties.
- **Registration** is self-registering static objects (like `TEST`), linked into a list whose head
  is `constinit`. `registry::verify()` (run by `app::run` and the tests) stops on duplicate type IDs
  or duplicate property IDs visible on one type.
- **Type checks:** `node.is<T>()`, `node.as<T>()` walk the registered base chain; this replaced
  `asSprite2D()`. An unregistered subclass reports its nearest registered ancestor.
- **Names:** `Node` has a `name_` pointer (not copied: string literals or scene data).
  `findNode("Sun/Moon")` (with `.` and `..`) returns nullptr if missing; `getNode<T>(path)` stops
  with a message naming the node, the path, and the missing child or the actual type.

Used by the scene loader (construct and set fields), the editor (node list and inspector) and
the converter (validation). One source of truth.

**Scripts (2026-11-27): a game's classes are registered by the build.** A game class is written in
one header in `source/` with `DL_NODE` in its body; before compiling, `dlscript`
(`tools/dlscript/`, built once like dlproject) reads each header with a text scanner
(`duality/asset_pipeline/source_code/script_scanner`, tested) and writes `build/gen/source/NAME.h.cpp`: the header's
`#include` and its `DL_TYPE`. Public fields become `DL_AUTO_FIELD` (a property if the type can be
one; otherwise, or when `const`, the compiler leaves it out: `registry::detail::canBeProperty`),
public `Signal`s `DL_SIGNAL`, a public `T name() const` with `void setName(T)` `DL_AUTO_ACCESSOR`,
public void methods (not overloaded, not overrides) `DL_METHOD`. A class with a hand-written
`DL_TYPE` (its header or any game .cpp) is skipped. An enum at file scope gets a `DL_ENUM` with its
value names (F12a; one with a hand-written `DL_ENUM` is skipped), so a field of that type is an enum
property; the names are in that header's generated file only, so a script in another header can't
use the enum as a property. A `StateMachine<Class, Enum>` member gets its table, built from the
methods named after the enum's values ("State machines"). The generated file is an ordinary game source,
so the DS code is what a hand-written `DL_TYPE` gives: no cost. Engine types keep hand-written
`DL_TYPE`. Rejected: C++ for scripts in two files (the owner found .h + .cpp + a member list
"horrid"); a scripting language (Lua: ~100x slower per node; Nim, on its branch, stays the
fallback if C++ still feels heavy); C++26 reflection (the DS compiler doesn't have it).
docs/learning/scenes.html, section 5, "Scripts".

## Scenes

**Done in 1d-2 and 1d-3** (`nodes/io/scene_format.h`, `scene_data.h`, `scene_loader.*`,
`node_ref.h`, `SceneTree`, `tools/scene_writer.*`, `tools/scene_converter.*`, `tools/dlscene/`).

- Editor format: JSON, `scenes/*.scene.json`, flat node list (see the design summary above).
  The converter compiles each scene to the binary format in `scene_format.h` (names become
  IDs, values become fixed point). The DS never parses JSON.
- DS: binaries are byte arrays in the ROM, registered with `DL_SCENE(name, bytes)`;
  `scenes::find(name)`. Later NitroFS. Node names and NodeRef paths point into these bytes, so
  they must outlive the scene (static arrays do).
- On the DS, scenes are fixed at build time but still instantiated at run time, by the same
  loader the PC uses: one code path for both platforms; only the current scene's nodes occupy
  RAM; level files can be swapped without relinking.
- **Loading** (`loadScene`): pass 1 reads every record and checks type, property, value size,
  enum value, texture and parent order against the registry, and adds up the memory needed
  (size + alignment per node, plus a pointer list); any problem, or too little scene memory,
  stops with the scene and node named *before anything is constructed*. Pass 2 constructs each
  node in scene memory via the registry, names it, sets properties (through setters), links it.
  Then every `NodeRef` is resolved. The caller makes the root the tree's root: `onEnterTree`
  (texture uploads), then `ready()`.
- **`NodeRef<T>`** (Godot's exported node references): a member set from the scene as a path
  relative to its owner, resolved before `ready()`; a wrong path stops loading with
  `getNode`'s message. Unset refs stay empty; using one panics.
- **Unloading:** the root leaves the tree (textures released), destructors run in reverse
  construction order, scene memory is reset. `setRoot` / `loadScene` unload first; a
  `SceneTree` destroys a loaded scene when it is destroyed.
- `SceneTree::changeScene(name)` only records the request; the app loop calls
  `applySceneChange()` at the end of the frame, when no node code runs.
- `app::run("scene")` (from data; what the engine's `main()` calls with `START_SCENE`) and
  `app::run(Node&)` (a root built in code). A touch-screen scene picker in development builds later.
- **Converter** (1d-3, `tools/scene_converter.*`, `tools/dlscene/`): reports every problem in a
  file as `file: node.property: message` with spelling suggestions, checks NodeRef paths, and
  fails the build. `START_SCENE` must name an existing scene.
- Budget check at load time (not build time), because `sizeof` differs between DS and PC.
- Later: scenes nested inside other scenes (instancing).
- **A scene per screen (decided and built 2026-11-28; `nodes/tree/scene_stage.h`, docs/learning/scenes.html
  section 10).** A scene file's `"layout"` is `"Dual"` (the default: both screens, one world) or
  `"Single"` (one screen, its own world from (0, 0); `"screen"` gives its default screen). The
  game has a `SceneStage` of two `SceneTree`s, one per 2D engine, each with its own physics,
  cameras, GUI focus and pools: a Dual scene fills the first and empties the second; a Single
  scene fills the tree of the screen it is loaded on (`app::stage().changeScene(name, screen)`;
  a node's `tree()->changeScene` replaces its own screen's), and the other runs on undisturbed.
  A Single scene's nodes get `screens` set to its screen as they enter (`SceneTree::pinScreens`),
  and its tree's layout moves its screen to world y 0 (`layoutFor`). `moveScene` and
  `swapScreens` flip which engine drives which screen (`DisplayState::mainOnBottom`, one
  register bit): no upload. **Engines and screens are two types** (`platform/display_state.h`):
  `Engine` (Main, Sub) indexes everything below the stage (DisplayState, the renderer, the
  platform, VRAM, palettes, `screen::` effects, ScreenLayout's halves); `Screen` (Top, Bottom)
  is a physical screen, used only by `SceneStage`'s API, scene files' `"screen"` and the
  stylus; `SceneStage::engineOn` maps one to the other. The stage alone decides what concerns
  both trees (which tree a scene goes to, emptying the other, effect resets, input muting);
  a tree knows only its scene, its engine, and that its changeScene goes through the stage. The stylus goes to the tree on the bottom screen; one focused
  control across both (`GuiInput::pairWith`). The trees share one block of scene memory from
  its two ends (`BumpAllocator::shareBlock`) and one frame block: the second tree costs about
  8 KB (its physics server and queues). A node's `tree()` is its screen's; `app::stage()` is
  both (there is no `app::tree()`: with two trees it would be arbitrary).
  Scene format version 3 (a 16-byte header with the layout and screen). **Transitions per
  screen (step 2, 2026-11-28):** a tree's transition covers its screens and mutes its own
  scene's input only (the app loop sets `input::setMuted(tree.mutesInput())` around each
  tree's GUI and process passes); `moveScene` / `swapScreens` take a transition over both
  screens (the stage's own `TransitionPlayer`; the engines trade screens on the covered
  frame); `changeScenes(top, bottom, transition)`. Example: `examples/screens` (a level on top,
  an inventory below whose buttons swap, move and reload; both keep their state). **The
  editor's side (step 3):** the canvas toolbar's **Scene** button (Both screens / Top screen /
  Bottom screen; `SetSceneSettingsCommand`, undoable); a one-screen scene previews on its
  screen's engine, in its own world (one frame in the World view); "Beside:" picks another
  one-screen scene shown dimmed on the other screen in the Screens view (shown only there; editor settings, per
  project and scene, never in the game); the inspector hides `screens` on its nodes. **A start
  scene per screen:** project.json's optional `startSceneOther` (`START_SCENE_OTHER`, set in
  Project settings), a one-screen scene loaded on the screen `startScene` leaves free;
  F6 (this scene) starts the scene alone. **Slides** (2026-11-28): `Transition::slide(frames)`
  across the hinge for moves and swaps, `slide(frames, side)` for scene changes; the renderer draws
  shifted, BG1 scrolls, a mask that only hides covers the uncovered strip (docs/learning/transitions.html,
  section 6). A continuous slide by display capture isn't built. A Keyboard draws with its scene's engine (a Dual scene's: the sub engine), so it
  follows its scene; on the top screen it shows but can't be tapped.

## Memory

- **Scene memory** (a `BumpAllocator` in `SceneTree`, `DL_SCENE_MEMORY` bytes, default 64 KB):
  all nodes of the current scene come from one fixed block; it is freed as a whole on scene
  change. No fragmentation, nothing to leak. Done in 1d-2. The game's two trees (one per
  screen) share the block from its two ends (2026-11-28); a tree on its own (tests, the
  editor) takes its own from the heap once.
- **Pools:** `ScenePool<T>` (`nodes/tree/scene_pool.h`) for scene instances spawned at runtime
  (`spawn()`, `queueFree()`), its slots taken from scene memory in the owner's `ready()`.
- **Frame memory** (a `BumpAllocator`): scratch memory, reset every frame.
- **Exhaustion** stops with a clear message (budget, usage, scene name), never silent corruption.
- **References:** plain pointers for now. Generation-checked handles once pools make dangling
  pointers a real problem.
- **Engine limits** (2026-12-13): every size the engine reserves at start (scene and frame memory,
  the tween, connection and overlap pools, the renderer's lists, a Label's length; 27 in all) is a
  macro in `core/memory/engine_limits.h` with a `_DEFAULT`. A game changes them in project.json's
  `"limits"` (the editor's Project Settings > Engine limits: memory first, the rest under Advanced,
  the hardware's own limits beside them, read-only). dlproject writes them as `LIMIT_DEFINES`;
  duality.mk adds them to `DEFINES`, so a game with its own limits gets its own engine folder, and
  rebuilds its own and generated objects when they change (`build/limits.list`): they include
  engine headers whose classes change size. The table the tools read
  (`asset_pipeline/project/engine_limits_table.h`) holds each one's range, its DS cost per unit
  (RAM, and stack for the three kept on the 16 KB stack) and its help; the editor sums the costs.
  Every panic at a limit names its setting. Decided against: runtime sizes (the arrays stay static,
  so the DS pays nothing) and hiding the rarely met ones (the owner: no restriction only the
  engine's source shows). The editor's preview makes its tree with the game's scene and frame
  memory; its other limits are the defaults.

## Resources

- A `Texture` is a name, a legal sprite size and a **pixel source** (`render/textures/texture.h`). It is
  the one resource type sprites and the renderer see; the source only decides how pixels are
  produced on first upload. Each source has a named constructor (the plain constructor is
  private):
  - `Texture::procedural("arrow", 32, 32, drawArrow)`: the generator draws 8bpp palette indices
    into a `Canvas`, row by row; the engine converts to the hardware's 8x8 tile order and
    uploads. The same generator will run in the editor.
  - `Texture::fromData(name, data)`: imported art (Phase 6). The art converter writes the
    pixels (4bpp or 8bpp, already in tile order, all frames), the palette and the size into a
    generated `art.cpp`; uploading is a plain copy. Art larger than 64×64 is a **background
    texture** (`TextureKind::Background`, 6c): distinct 8bpp tiles and a map, for `Background2D`;
    its tiles go into the screen's image tile pool and its palette into an extended background
    palette (`sprite_palettes::acquireBackground`).
  (Lookup by name arrives with the registry in step 1d.)
- **Upload follows the tree, per screen, reference-counted:** a `Sprite2D` acquires its texture on
  each of its `screens` when it enters the tree (`onEnterTree`) and releases it when it leaves.
  The first user on a screen generates and uploads; the last one frees the VRAM. Scene loading
  is therefore where uploads happen, with no separate preload list. `setTexture` / `setScreens`
  move the references while in the tree.
- Colour (Phase 6): an imported texture has a palette of its own and takes a palette slot per
  screen while shown (`render/textures/sprite_palettes.h`, reference-counted, equal palettes shared):
  4bpp textures one of the 16 palettes of 16 in palette RAM, 8bpp textures one of the extended
  palettes 1-15. Procedural textures use the shared palette, extended palette 0, which the game
  fills with `render::setPalette`; colours are `rgb15(r, g, b)`. Index 0 is transparent.

## DS renderer

`nodes/servers/renderer.cpp`, run every frame after the propagation pass. It contains no hardware calls
(it only fills a `DisplayState`), so all of the following is unit-tested on the PC.

1. Collect visible `Sprite2D`s that have a texture (`MAX_COLLECTED` = 512). For each, compute
   the hardware matrix once: none if the global 2x2 matrix is exactly identity; otherwise the
   inverse (screen -> texture) in fx8. A sprite scaled to zero, or so small that the inverse
   overflows fx8's 16 bits (scale below ~1/128), is skipped instead of panicking.
2. Sort: higher `z` first (lower OAM index is drawn on top); equal `z`: later in the tree on top.
3. Per screen: skip sprites not allowed there or whose box doesn't overlap it (world -> screen
   via `ScreenLayout::worldTop`). Rotated/scaled sprites get double size, and share any identical
   matrix already allocated on that screen (e.g. children that only inherit a parent's rotation).
4. Hardware wrap: a box's rows past 255 wrap to the top of the screen. A doubled box that would
   cross row 255 (only 64-tall textures near the bottom edge) is drawn without double size:
   clipped corners instead of a ghost image at the top.
5. Limits: beyond 128 sprites per screen the rest are dropped; beyond 32 distinct matrices the
   rest are drawn unrotated. Both are counted in `RenderStats` (shown by the demo's overlay).
6. Image layers (6c): per screen and layer, the last `Background2D` in the tree that overlaps the
   screen; the cells on screen (33×25) are written into a window the renderer keeps
   (`ImageMap`), plus a fine scroll of 0-7 pixels. The `DisplayState` points at the window
   with a version (`ImageLayerState`); the window is rebuilt, and its version raised, only when
   the image crosses into another cell or changes, so the platform copies it into VRAM only
   then. Measured (melonDS): ~200 µs per rebuild of a window, 14 µs per frame otherwise.

Measured in the node_tree example (13 nodes, 11 sprites): the whole engine (process, propagation,
renderer) costs about 5% of a frame. Debug text is the expensive part (about 2% of a frame per
printed line), so overlays print their labels once and update only the numbers.

## Platform interface

`platform/display_state.h` (plain data) and `platform/platform.h`:

```cpp
struct DisplayState {                  // what the display hardware should contain this frame
    ScreenState screens[2];            // per screen: OamEntry sprites[128] + count,
};                                     //   AffineMatrix matrices[32] + count, BgMap bg[2] (32x24 entries),
                                       //   ImageLayerState images[2] (window pointer, version, scroll)
namespace platform {
    void init();
    const ScreenLayout &screenLayout(); // screen sizes and positions in world space
    void pollInput(input::RawInput&);
    TileHandle uploadTiles(Screen, const uint8_t *tiles, int width, int height, SpriteFormat, int frames);
    void freeTiles(Screen, TileHandle);
    void setSpritePalette(Screen, int first, const uint16_t *colors, int count);   // palette RAM (4bpp)
    void setSpriteExtPalette(Screen, int palette, int first, const uint16_t *colors, int count); // 8bpp
    void setBackdrop(Screen, uint16_t color);
    void uploadBgTiles(Screen, BgLayer, int first, const uint8_t *tiles4bpp, int count);
    void setBgPalette(Screen, int palette, int first, const uint16_t *colors, int count);
    int uploadImageTiles(Screen, const uint8_t *tiles8bpp, int count); // image tile pool (6c)
    void freeImageTiles(Screen, int first);
    void setBgExtPalette(Screen, int palette, int first, const uint16_t *colors, int count);
    int frameTimePercent();
    void present(const DisplayState&);  // write RAM copies, wait for VBlank, copy to hardware
}
```

`AffineMatrix` stores (pa, pb, pc, pd) in GBATEK's naming; the DS layer passes them to libnds as
(pa, pc, pb, pd), because libnds takes the matrix by columns. All VRAM uploads go through one
function that flushes the data cache before DMA (see Hardware rules).

The implementation is chosen at link time; there are no virtual calls. `present` converts the
`DisplayState` into libnds' RAM copy of OAM (`oamSet`), and `oamUpdate` copies that 1 KB into the
real OAM during VBlank. (Writing OAM directly from `DisplayState` would save one small copy per
frame; not worth it yet.) See [ds-video.html](learning/ds-video.html) for a visual walkthrough.

## World space

One coordinate system for both screens. Top screen y in [0, 192); gap [192, 192 + G) with
G = 64 by default; bottom screen [192 + G, 384 + G). x in [0, 256) on both.
Screen sizes and positions come from `platform::screenLayout()` (`ScreenLayout`) and are never hard-coded.
`touchWorld()` converts stylus coordinates. Later: a `Camera2D` per screen.
A Single scene (one screen) has its own world instead: its screen at y 0, x in [0, 256)
(`SceneTree::layoutFor`; docs/learning/scenes.html, section 10).

## Frame pipeline

```
pollInput -> tree.process() -> global transforms -> apply queueFree / changeScene (end of frame)
-> renderer -> DisplayState -> present (VBlank, copy) -> next frame
```

One fixed step per VBlank (59.83 Hz), no `dt`. An overrun repeats the frame (the game slows down,
it doesn't skip ahead). Input is a global snapshot taken once per frame.

## Debug tools

- A budget overlay you can toggle: CPU %, sprites n/128 and matrices n/32 per screen, VRAM used,
  scene memory used, drop counters.
- **The resource monitor (PC host, F4; step 3a', done 2026-11-26):** a second window, drawn with
  Dear ImGui in the editor's identity (`pc_tools/monitor/`). Panels: Overview (first what needs
  attention: anything that failed, is full or past three quarters at its highest, each a link to
  its tab; then every counter, the two screens side by side, now and highest against capacity),
  Sprites (each screen's OAM entries and the node each came from; a click outlines it in the
  game), Graphics memory (sprite VRAM, image tiles and label tiles as maps of blocks with their
  owners, fragmentation; palette slots, colours, owners), Memory (scene memory, pools, nodes by
  type), Sound (music, jingle, effects playing), Time (PC
  microseconds per frame stage, `app::frameTimes()`, plus the host's own work). Counters are read
  every frame, details only while the window is open. Everything comes from the engine's own books
  (the block allocators, `sprite_palettes::contents`, `SceneTree::firstPool`), so it is exact,
  except node sizes, which are the PC's (8-byte pointers). Names are plain words ("rotation/scale
  slots", not "matrices"); hovering one shows what it is (`CounterInfo::help`; reworded for
  newcomers 2026-11-28). Fonts: IBM Plex, compiled in as arrays (`tools/embed_bytes`, "Portable
  Linux builds").
  **Tooling costs the DS nothing (decided 2026-11-26):** what only the tools need is recorded on
  the PC side. The renderer writes OAM owners only into an `OamOwners` record the monitor hands it
  (`Renderer::recordOwners`; on the DS a null pointer); effects are logged by the PC host's audio
  (`pc_tools/monitor/effect_log.h`); the new accessors are inline or dropped by the DS linker
  (`--gc-sections`). Frame-stage times (`app::frameTimes()`, 40 bytes, 11 timer reads a frame) are
  kept in raw ticks, converted only by a reader, and stay for a DS overlay.
- **Replays in the PC host (G3, done 2026-12-11; docs/engine-gaps-plan.md):** a session can run a
  scene, act in it and look, with no window in focus and no input injected into the desktop.
  `--input FILE` plays an input script (`core/input/input_script.h`; the recorder in `platform/pc/input_script/`) in place of the keyboard and
  mouse, through the same `RawInput` the keyboard fills: lines of frames and what is held
  ("0-59 Right", "60 A", "90-150 A Up", "200 touch 128 96", "240-250 touch 40 96 -> 200 96" (a moving
  stylus), "300-310 lid"; ranges inclusive, frames
  from the game's first, lines that overlap combine). `--frames N` quits after N frames,
  `--capture F1,F2 PATH` saves both screens (top above bottom, 256x384) as `PATH-F.png`, `--print
  NODE:PROPERTY` writes a property when the host quits (`pc_tools/node_values`: metres, degrees,
  `#rrggbb`, as scene files write them), and `--record FILE` writes the owner's play as a script.
  **Decided with the owner (2026-12-11):** a replay's window is hidden (`--show` shows it at the DS's
  speed, never taking focus); hidden, frames run as fast as the PC goes and there is no sound; a
  panic or crash in a replay exits with code 2 instead of waiting on a message box; the end-to-end
  check replays the look test (`tools/replay_test.sh`, run by the tests when its PC build exists) rather
  than a game kept for the test. With the lid shut in a script, the replay sleeps through those
  frames, as the DS shows nothing while asleep.
- **Replays on the DS (G3b, 2026-12-11):** `build REPLAY=replays/FILE.txt` builds
  `build/ds-replay/NAME.nds` (`ds-debug-replay` with `DEBUG=1`), which plays the script from the first
  frame in place of the buttons (`duality/input_replay.h`, `app::playReplay`), logs each second's frame
  times (`FrameWatch::summarize`) and at the end the worst second (`FrameWatch::worstSecond`: the most
  drops, then the slowest frame), which the frame-time overlay then keeps showing. For measuring the
  console on the same play every time. The script is compiled in as text by a generated `replay.cpp`
  (the only object that differs); a ROM built without REPLAY has none of it (the linker drops it). A
  script that closes the lid panics (nothing would open it). Found: melonDS on Windows writes its log to
  a console of its own, not to a redirected stdout, so a session can't read a melonDS replay's log; the
  overlay's worst second, or the DSi's Wi-Fi log (`DEBUG=1`), carries the result.
- Assertions in development builds; a crash screen with message, file and line.
- `START_SCENE` and the scene picker.

## The editor's known limitations

Kept current: remove an entry when it is fixed.

- *Behaviour:*
  - A ScrollContainer clips in the canvas as in the game: items outside its box are not drawn, and
    are edited by setting its `scroll` in the inspector or picking them in the scene tree.
  - The preview uses the game's scene and frame memory but the default for every other engine
    limit: a scene past a raised count (more Labels than the default) stops in the preview with
    the limit's message, and Labels are cut at the default length.
  - Materials (`materials/*.material.json`) are picked by name in the inspector but edited only
    as files (no material inspector yet). A mesh's `layers` is a plain number (no layer names,
    unlike collision layers).
  - The 3D view's handles (3D-13, docs/learning/3d.html 5l) move only the main selected node (2D moves the
    others along; 3D doesn't yet), and arrow keys don't nudge 3D nodes. A scene (not a model)
    dropped into the 3D view gets a 3D position even if its root is 2D (the converter then
    reports it: undo). A camera's or light's own settings (fov, size) have no handles: use the
    inspector. The 3D view draws on the CPU at the canvas's size,
    redrawn only when something changes; a very large canvas over a heavy scene may still lag
    while orbiting. 2D nodes don't show in it (use World or Screens), and a raw-commands scene
    (`tree()->geometry()` in `ready()`) shows nothing there, as no game code runs in the editor.
  - The scene shown beside a one-screen scene (Screens view) is loaded when the tab becomes
    active or the layout or choice changes: edits to it in another tab show after switching
    back. The World view shows a one-screen scene alone (the two scenes are separate worlds).
  - NodeRef values (a World's `walker: "Level/Objects/Walker"`) don't follow a rename or a move
    of the node they name. The converter reports a broken one when the game builds.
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
  - The inspector re-reads an instance's scene (its file) every frame while a node from it is
    selected. This is cheap at our scene sizes; cache it if profiles say otherwise.
  - A map's scene can't be opened in the editor, because it is made from its file in `maps/`
    (edit that in Tiled).
  - Textures that game code draws itself show as placeholders on the canvas.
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
    shared properties, blank where they differ); rotate and scale handles, gizmos, Save branch,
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

## Phase log

Phases 2 to 19 (the PC host and editor, then the 2D engine piece by piece, then 3D) are in
docs/learning/phase-log.md, with what each built, when, and its decisions. Grep there for a phase or
a name you build on.

- Phase 2 and 3: PC host and editor
- Phase 4: spawning, signals, collision (first game)
- Phase 5: text (the first of the gaps before the editor; done)
- Phase 6: imported art
- Phase 7: sound and music
- Phase 8: screen effects, transitions, tweens, buttons
- Phase 9: save data
- Phase 10: on-screen keyboard
- Phase 11: the console (clock, settings, lid, log)
- Phase 12: physics bodies
- Phase 13: tile maps, cameras, draw order (design)
- Phase 14: the compositor (2026-11-28)
- Phase 15: finishing 2D (2026-11-28)
- Phase 16: the ROM's files and streamed music (2026-11-28)
- Phase 17: chip sounds (2026-11-29)
- Phase 18: the microphone, the battery, the backlight (2026-11-29)
- Phase 19: 3D (design 2026-11-29)

## Navigation (G12, 2026-12-13)

The plan and the owner's decisions: docs/engine-gaps-plan.md, G12.

- **Built (G12a): grid search and 2D.** `core/navigation/` is plain integer C++: `NavigationGrid` (one
  bit a cell, 8 neighbours, costs 10/14, octile estimate, no corner cutting; `lineOpen` is a supercover
  line with the same corner rule), `PathSearch<Graph>` (A* with a binary heap and decrease-key, so the
  open list never holds a node twice; `step(budget)` gives the same path however it is split),
  `StringPull<Graph>` (walks back from the goal, keeps the 32 points nearest the start, `truncated` past
  that), `NavigationQueue<Graph>` (requests linked in by their owners, served in order; work units are
  expansions plus cells looked at by string pulling; blocked ends snap to an open cell within 2).
- **Memory.** `SearchMemory::shared()`: 16 bytes a cell of the largest region (8 scratch with a stamp in
  the cost's top byte, 8 open list), allocated with `new` when a region builds its grid on its first
  frame and grown only by a larger map; its `user` keeps two regions' searches from interleaving. A
  region's blocked bits are allocated the same way. Neither happens again while the map stays the same.
- **Rows a power of two apart** (measured, melonDS, 2026-12-13): with `node % width` in the estimate, a
  unit cost 11.0 us on average and the chase replay's worst navigation frame 1288 us (154 units); the
  ARM9 has no divide instruction. The grid's stride is now the width rounded up to a power of two, so x
  and y are a mask and a shift; the search memory holds the unused node numbers past the width. That
  gave 9.0 us a unit, 1073 us for the worst frame: division was a fifth of the cost.
- **The search runs from ITCM.** `PathSearch::step` is `DL_HOT`, and everything it calls is
  `DL_HOT_HELPER` (always inlined): GCC left the neighbour visit, its lambda and the heap's pop out of
  line as Thumb in main RAM even with `step` in ITCM (`nm` on the ELF shows where each went). The
  neighbours are listed into an array and handled in one loop, so the work isn't copied into each of the
  8 neighbour cases: `step` is 3.4 KB of ITCM (7 KB before that). Measured (melonDS, chase replay):
  4.0 us a unit at best, 4.7 on average; the worst frame 739 us for 154 units (4.8 us a unit).
- **`expansionsPerFrame` defaults to 200** (recommended share, open to the owner's change: navigation under
  1 ms of the 16.7 ms frame): 200 x 4.8 us = 960 us. A game with time to spare raises it per region.
- **Nodes** (`nodes/2d/navigation/`, above physics): `NavigationRegion2D` (a tile with any shape on a
  layer in `collisionMask` blocks; rebuilt when the `TileMapLayer`'s map changes, which is the only
  change a tile map can have: there is no per-cell edit yet) and `NavigationAgent2D` (a child of a
  `CharacterBody2D`; replans when the target leaves `replanDistance` cells of the last goal, or once when
  stuck; a corner counts as passed within an eighth of a cell, since half a cell let the body cut the
  corner and rest on the wall's edge).
- **Changed from the plan:** `expansionsPerFrame` is a property of the region, not a project setting
  (the region owns the queue, and project settings don't reach the engine at run time); each region has
  its own queue, sharing the one search memory.
- **Editor:** `NavigationRegionGizmo` tints blocked cells of the selected region; Ctrl+click places a
  preview start and goal (handles to drag) and draws the search's cells, the pulled points and the
  expansions.
- Tests: tests/core/test_navigation.cpp, tests/nodes/2d/test_navigation2d.cpp. Demo: examples/showcase
  `chase` (map written by make_chase_map.py), replay `replays/chase_run.txt`: on the PC, 9 of 900
  frames do navigation work, at most 154 units.
- **Measured on the overlay**, since melonDS's log can't be read by a session: regions add their queue's
  ticks and units to `navigationFrameCost` (`core/navigation/navigation_cost.h`), and the frame-time
  overlay's last row, `nav Xus Yu A/Bns`, shows, since the start and over frames with work only, the
  slowest navigation frame (X us, Y units) and a unit's cost in ns on average (A) and at best (B, over
  frames of 32 units or more). Best, because a frame with no work once timed 1162 us: something outside
  the search can land in the window, and that only adds time.
- **Built (G12b): 3D bake, agents and editor.** `NavigationHeightGrid` (core) is the second data source:
  per cell a height byte and a flags byte (`WALKABLE`, `FLYABLE` from the bake, `CLOSED` at run time),
  rows a power of two apart as in 2D. One grid object is one way of moving: a walker needs `WALKABLE`
  and steps at most `maxStepUnits` between neighbours (a diagonal also between its side cells and the
  corner cell); a flier needs `FLYABLE` and ignores heights. `grid_walks.h` holds the supercover line and
  the nearest open cell for both grid kinds, with `stepOpen` asked at every step, so string pulling never
  makes a straight run over a step the search would refuse.
- **The bake** (`asset_pipeline/navigation/navigation_baker.h`, between `models/` and `scenes/`) asks the
  engine's own physics, so it sees shapes and meshes as the game's bodies do: per cell a ray down from
  30 m above the region (the first surface no steeper than `maxSlope`; steeper ones are passed through,
  so a pitched roof doesn't become the floor), a capsule from `maxStep` to `agentHeight` above the floor
  for "room to stand and no wall within the radius", a ball at `flyHeight` for flyable. Only
  `StaticBody3D`s on `collisionMask` count. Heights are 255 steps from the lowest floor to the highest.
  `overrides` (text, one rectangle a line, `navigation_overrides.h`) are applied last. Recast is credited
  for the ideas.
- **Where the bake lives.** The scene run (dlscene) loads each scene that has a region (itself, or
  through an instance) into a tree of its own in editor mode, with the models' collision meshes
  converted whole, and writes a `NavigationBake` per region into scenes.cpp, named
  `"<scene>:<path from the scene's root>"`; the build prints each bake's cells and time (looktest: 32x32,
  4 ms). The region finds its bake by that name's hash on its first frame and copies only the flags to
  RAM (heights stay in the ROM data). The PC host and the editor convert scenes as they run, so they set
  `NavigationRegion3D::bakeMissing` to `bakeLive`, which bakes from the live tree (static bodies are
  placed when they enter, before any process). On the DS the pointer is null and a missing bake panics.
- **Changed from the plan:** the flags byte has `CLOSED` rather than "room for 6 more" (setBlocked must
  open a cell back to what the bake found); the region has `collisionMask` and `expansionsPerFrame`; the
  agent has `gravity` (the plan left vertical velocity "to gravity", and `CharacterBody3D` adds none);
  walk and fly requests have a queue each in the region, sharing one budget and taking turns going first.
  `Particles3D` no longer logs a missing effect in editor mode (the bake's load has no effects).
- **Measured** (melonDS, looktest `walk_up_the_steps.txt` with a walker and a flier chasing the wizard):
  4.4 us a unit on average, 1.5 us at best; the worst navigation frame 1212 us for 203 units at the
  default 200. Lowered to 160 the worst was 1142 us: barely less, so most of it is the outside time
  noted above, not the search. A 3D unit costs no more than a 2D one, so the default stays 200
  (200 x 4.4 = 880 us). `PathSearch<NavigationHeightGrid>::step` is 4 KB of ITCM, nothing of it out of
  line (`nm`).
- **Editor** (`editor/canvas/view_3d/navigation_region_tool.h`): a selected region's cells as squares on
  their floors coloured by flags; a bar with Bake, Paint (a toggle: while on, a drag paints overrides, one
  undoable step a stroke, and clicks select nothing), the brush's value and size, and Walk / Fly;
  Ctrl+click twice previews a path. Buttons and fields drawn over the 3D picture used translucent hover
  colours, so a bright sky showed through: the style now mixes those with the panel colour once
  (`monitor_style.cpp`, `solidOnPanel`), the same on panels and solid over the picture.
- Tests: tests/core/test_navigation_height_grid.cpp, tests/asset_pipeline/test_navigation_bake.cpp,
  tests/nodes/3d/test_navigation3d.cpp. Demo: examples/looktest `play` (Walker, Wisp; the brambles'
  body is on layer 2, which the bake doesn't see, and closes its cells until burned).

## Timer (F1, 2026-12-17; plan in docs/game-features-plan.md)

`Timer` (`nodes/tree/timer.h`, beside tweens) emits `timeout` after `waitTime` seconds, once with
`oneShot` or repeating, with `autostart`, `paused`, `start()`, `stop()`, `isStopped()` and `timeLeft()`.
`waitTime` is in seconds (`fx12`) like `AnimationPlayer` and `NavigationAgent2D`, and `start()` turns it
into whole frames, rounded to the nearest and at least one. Counting frames makes a 1-second timer fire on
exactly the 60th frame; subtracting 1/60 s in `fx12` each frame would drift (68/4096 a frame, 4080 a
second) and fire a frame late. A repeat re-reads `waitTime`, so a handler can change the next wait (the
catcher shortens it each level). `timeout` is emitted after the restart, so a handler may stop the timer.
Leaving the tree keeps the count; it resumes on re-entering. `waitTime` is capped at 3600 s, where
`waitTime * 60` still fits in `fx12`.

## Coroutines (F13, 2026-12-21; plan in docs/game-features-plan.md)

A node's member function returning `Coroutine` (`nodes/object/coroutine.h`) can `co_await` a signal
(its value comes back), another coroutine, `waitFrames(n)`, `waitSeconds(s)` and `waitUntil(condition)`.
This is Godot's `await`, done with C++20 coroutines. The owner chose it over a sequencer class or new
tween steps: one mechanism covers every kind of wait, and later features (the message log, dialogue)
can be awaited with nothing added.

- **Frames from a pool.** The compiler puts a coroutine's locals and its resume point in a frame and
  asks the promise's `operator new` for it. The pool hands out `DL_COROUTINES` (8) slots of
  `DL_COROUTINE_FRAME_BYTES` (256); a frame's address gives its slot. Too big or too many panics, with
  the size needed. Measured from the DS build's code (the size is the constant passed to
  `allocateFrame`): the showcase duel's `fight` 88 bytes, a turn 68, `lunge` 56. The PC's frames are
  larger (8-byte pointers).
- **Owner.** The promise's constructor receives the function's arguments, `*this` first, so a member
  coroutine knows its node without being told; a free function must take a node first, and anything
  else is a compile error. A node flag (`ownsCoroutines_`, in the bit-fields: Node's size is unchanged)
  makes leaving the tree scan the pool only for nodes that started one. Leaving the tree destroys the
  node's coroutines where they wait, as its tweens stop.
- **Never freed while running.** A coroutine stopped by its own code (it removes its node) is marked and
  destroyed at its next `co_await` or its end, since the frame is in use.
- **Signal waits** are one-shot waiter connections (`signal.h`): no target node, a link back to the
  awaiter's `Connection *` instead, cleared when the connection ends for any reason. The handler
  disconnects itself, stores the values and resumes the coroutine inside the emit. Handlers now receive
  their `Connection &` (target or link): no size change. A coroutine whose awaited signal is destroyed
  never resumes and ends with its node.
- **Frame waits** are checked by `coroutines::update()` after `tweens::update()`; the counter advances
  after the pass, so `waitFrames(n)` made during a frame resumes `n` frames later whether it was made in
  `process()` or in the pass. `waitSeconds` rounds like Timer.
- **Cost (melonDS, the duel replay):** the worst second's tweens row, which now holds coroutines too,
  7 µs; process 95 µs; 0 dropped. The resource monitor shows the pool and the largest frame since start-up
  (one compare per coroutine start on the DS).

## Keyframe animations (F6, 2026-12-18; plan in docs/game-features-plan.md)

A keyframe animation moves node properties and calls methods on a timeline, for cutscenes, title intros
and doors with several moving parts. It is data (`nodes/tree/keyframe_animation.h`), written as
`animations/NAME.anim.json` and converted by dlscene's keyframe run (`asset_pipeline/scenes/
keyframe_converter.h`, `build/keyframes.cpp`). `AnimationPlayer` plays it: its `library` names the file,
its animations are "NAME/ANIMATION", looked up before the model's.

**Decided with the owner (2026-12-18):**
- One player for both kinds, as Godot does: `play`, `queue`, `pause`, `stop`, `advance`, `speedScale` and
  the signals behave the same. Keyframe animations don't crossfade (a blend time is ignored; `fadeOut`
  stops), and need no skeleton. `AnimationPlayer` stays in `nodes/3d` for now.
- Animations live in their own files, not in the scene, so scenes share them.
- Tracks: values and method calls. A sound is a method key on an `AudioStreamPlayer` (`play`).
- The editor gets a full timeline panel (part 2).

How it works. A track names its node by path from the player's parent ("." the parent), the node's type and
one member. Naming the type lets the converter check every value against the registry without knowing
which scene plays the file. Values are packed as tweens pack theirs (`nodes/object/packed_value.h`, now
shared by both): blended from key to key along the earlier key's `Trans` / `Ease`; a `step` track holds each
key's value; bool and enum properties change at the key. Angles are degrees in the file and not wrapped,
so 0 to 720 turns twice. Method tracks call registered methods without arguments
(`MethodInfo::call`, filled by `DL_METHOD` for those). A key fires on the frame the time reaches it; the
keys at 0 fire when the animation starts; on a loop a key at the length is the next round's 0.

Times are whole frames (60 a second, as F1's Timer), the length 1/60 s to 1092 s. Each frame the player
finds every track's node by its path and the property by id, then writes it through its setter. Finding
nodes every frame instead of keeping pointers means a node freed or replaced during the animation is
never touched through a stale pointer; the cost is a path walk and a property search per track per frame.
Measured in melonDS with `examples/showcase/replays/curtain_open.txt` (the `curtain` scene: four property
tracks and a method track): the worst frame's process stage took 151 µs against 74 µs with the
animation not started, so about 19 µs a property track a frame.

The scene run checks that each AnimationPlayer's `library` names a model or an animation file, so a typo
is a build error instead of a panic in `play()`.

**The editor's Animation panel (part 2).** A tab beside Output (`editor/panels/scene/animation_panel.h`).
It shows the AnimationPlayer selected last (its tab comes to the front, without the keyboard focus)
and keeps it while other nodes are selected; Pin keeps it when another player is selected. A top bar (the animation, New / Rename / Delete, length, loop, play,
the playhead's time), one row for the selected key (frame, value, curve), then the tracks: names on the
left, keys on a timeline in seconds on the right. The file is an `AnimationFile`
(`editor/document/animation_file/`): its JSON with edits and its own undo, by snapshots, since it isn't a
scene. Undo and Redo go to it while the panel has the focus; Save saves it with the scene; quitting or
closing the game saves it without asking. `RuntimeKeyframes` (`asset_pipeline/scenes/runtime_keyframes.h`),
the converter's runtime twin, holds every library converted in memory, and each edit replaces the open
one, so the preview plays unsaved changes and the converter's messages show in the panel.

**Decided with the owner (2026-12-18):**
- Scrubbing and playing write values onto the preview tree only (`canvas/preview/keyframe_preview.h`);
  the scene file never changes, and Stop rebuilds the preview. (Godot writes them into the scene and
  needs its RESET track to undo that.) Method keys aren't called in the editor.
- The panel follows the selection, with a Pin; a key's curve is set in the key row and in its
  right-click menu.

Keying: the Inspector's key button keys the value it shows (the scene's) at the playhead; the key row
then changes it. Tracks name a member by the engine type declaring it (`project/node_types/
animatable_members.h`), so the editor's registry knows it and can preview it; a game type's own
properties aren't offered (a hand-written track can still name them).

## Scrolling lists and focus neighbours (F3, 2026-12-18; plan in docs/game-features-plan.md)

`ScrollContainer` shows part of a list too long for its box and scrolls it. Its first child control is
the content, a `VBoxContainer` or a `GridContainer`, and the content's child controls are the items.
Each propagation it lays the content out (`Container::sortIfPending`), measures the items' extent along
its axis, places the content at `scroll` (whole pixels, so an item's sprite and label move together),
and passes its box down in `InheritedState::clip`. An item checks itself in `Control::propagate`: one
whose box doesn't fit whole is clipped, and so is everything under it.

A clipped node is still visible: `Node2D::isVisibleInTree()` (what the renderer and touches use) is
false, `isVisibleBeforeClipping()` (what d-pad navigation and focus loss use) is true. The d-pad can
therefore move the focus to a hidden item, and `Control::setFocused` tells every control above it
(`engineDescendantFocused`), so the ScrollContainer scrolls just enough to show it (`followFocus`), with
a glide of a quarter of the distance a frame (`smoothScroll`).

The stylus: the GUI pass hands a drag that starts on an item to the nearest control above that takes
it (`engineTakesDrag`: a ScrollContainer with something to scroll, the drag mostly along its axis),
unless the item uses drags itself (`engineUsesDrag`: sliders). The item is released outside its box,
so a Button isn't pressed. The container then gets the gestures (`engineGesture`): the list follows the
stylus, and a flick coasts, slowing by 1/16 a frame. With `pageSnap` the list rests on whole pages the
length of the box: a drag lets go onto the nearest page, a flick turns one page, and the focus turns to
the page holding it. `GridContainer` lays out `columns` to a row, each column as wide as its widest cell
and each row as tall as its tallest. It shares the on-demand layout of the boxes through a new
`Container` base. Hand-set focus neighbours (`focusNeighbourLeft`, `Up`, `Right`, `Down`) come before
the nearest control when set and reachable.

**Decided with the owner (2026-12-18):**
- Clipping hides whole items. A hardware window would clip to the pixel, but it clips by screen area:
  every other Label and sprite outside the box on that screen would vanish too, and transitions take
  both windows while they run.
- No `ItemList` node: a `VBoxContainer` or `GridContainer` inside the ScrollContainer holds the items,
  so each item is ordinary nodes with their own look.
- Page snap is in the engine so the launcher's 4x3 folder grid can move onto it, in a later launcher
  session.

The new containers are in `nodes/gui/containers/`. Measured in melonDS with `examples/showcase/replays/shelf_scroll.txt`
(20 list items, 24 grid cells): the worst second matched the same scene left idle in every total
but the GUI pass (37 µs against 18 µs); the idle run's worst second is the scene's start.

## Focus scopes (F11, 2026-12-19; plan in docs/game-features-plan.md)

A menu opened over another (an RPG's command window over its party window) is a focus scope: any
Control with `focusScope` on, usually the window's NinePatchRect. Showing it opens it, hiding or
freeing it closes it. `GuiInput` keeps the open ones on a stack of 8, the last opened on top. While
one is open, the d-pad search, hand-set neighbours and taps reach only controls inside the top one;
the windows below stay drawn. Each entry remembers its opener, the control that had the focus when it
opened, and closing gives the focus back to it, so B returns to the exact entry. On opening, the focus
moves to the scope's first control with `autofocus`, else its first the d-pad can reach; a control
focused by code inside it before it opened stands, and the opener is then the one focused before.
`ui_cancel` emits the top scope's `cancelled` and, with `closeOnCancel` (on by default), hides it. A
focused control that uses B itself (a Keyboard deletes with it: `engineUsesCancel`) keeps it.

How it works: `Control::propagate` notices a scope's visibility change and reports it to the GUI pass;
the next `GuiInput::update` applies the reports first thing, since opening and closing emit focus
signals, and propagate is no place for game code. Closes go first, from the top of the stack down, so
two windows hidden in one frame (a skill chosen closes the skill and command windows) end on the first
opener even when the windows are siblings in the tree: a closing scope whose opener is hidden too
leaves the focus nowhere, and the one below restores its own. A scope freed while open restores its
opener at the next update (its controls leave first and take the focus with them).

**Decided with the owner (2026-12-19):**
- Showing opens a scope, not `openScope()` / `closeScope()` calls: scene files and scripts only
  toggle `visible`, and a hidden scope can't be left open, trapping the focus.
- Scopes and F12's pushdown state stack are separate, joined by convention: a menu state's enter shows
  its window and its exit hides it; with `closeOnCancel` off, the window's `cancelled` pops the state.
- Keyboard's `cancelled` (B with no text) became Control's, one signal for "the player backed out";
  scene files connecting it by name still find it (signal lookup walks base types).
- Taps outside the top scope reach nothing (it is modal for the stylus too), so a tap can't leave a
  window open under a focus that moved out of it.

Shown in `examples/showcase` scene `camp` (party, command and skill windows) with
`replays/camp_windows.txt`. melonDS: the GUI pass at most 23 µs in the worst second, which is the
scene's start (the same numbers in a second run).

## State machines (F12a, 2026-12-21; plan in docs/game-features-plan.md)

**The naming rule, the one thing a user must know.** A script declares an enum of states at file
scope in its header and a member `StateMachine<Class, Enum> brain;`. Each state's code is in the
class's methods named after it: for a state `Chase`, `chaseEnter()`, `chaseProcess()` and
`chaseExit()` (the value with a small first letter, then the part). Each is optional, private is
fine, and each is `void`, takes no arguments, and is neither static nor const. Nothing is listed by
hand: dlscript finds the methods and writes the table. The rule is the first thing on the
StateMachine page of the editor's Docs (the `@page` block in `core/state_machine.h`).

```cpp
enum class EnemyState { Guard, Chase, Return };
class Enemy : public CharacterBody2D
{
    DL_NODE(Enemy, CharacterBody2D)
public:
    StateMachine<Enemy, EnemyState> brain;
    void process() override { brain.process(*this); }
private:
    void guardProcess() { if (seesPlayer()) brain.change(EnemyState::Chase); }
    void chaseEnter() { agent->targetNode = hero; }
};
```

**Mistakes are reported by the build, naming the method it expected** (`script_scanner.cpp`,
`findStateMethods`; dlscript prints `header:LINE: error:` and stops the build on an error):
- error: a name that differs from a state method only in case or underscores (`ChaseEnter`,
  `chase_enter`); a state method of the wrong shape (arguments, a return value, static, const); a
  machine whose enum isn't at file scope in the header, whose first argument isn't the class, or
  with an initializer.
- warning: the state's name followed by another engine's word or a near-miss (`chaseUpdate`,
  `chaseTick`, `chaseEntr`); a method named like a state method of a state the enum lacks
  (`attackEnter`); a machine with no state methods at all (unless one of the above explains it);
  one method serving states of two different enums.
- at run time, if dlscript never saw a machine (the class or enum in a namespace, an alias for the
  type): the first use panics, naming the owner and the enum and what dlscript needs.

**How it runs.** `change()`, `push()` and `pop()` queue (4 at most); `brain.process(*this)` applies
the queue, runs the current state's process, then applies what that queued. The first `process()`
enters the starting state. Changes an enter or exit queues apply in the same loop; 16 in one call
panics as a loop. With a third argument (`StateMachine<Camp, CampWindow, 3>`) it is a pushdown
machine: a push enters the new state without exiting the one below, a pop exits the top without
entering the one below again. No heap: the table is static data in the ROM; the machine holds the
stack (4 bytes a slot on the DS), the queue and a few counters.

**The table.** The generated file defines `struct DlStateTables_Class` (DL_NODE befriends it, so
private methods can be named) with one `StateEntry` array per enum, in the enum's order, and sets
`StateTable<Class, Enum>::written` from a static initializer, before any scene loads. Two machines
over one enum share it. Considered and rejected: the table written by hand (the first version;
the owner found it tedious, 2026-12-21); a function DL_NODE declares and the generated file
specializes (GCC can reject a specialization after a header has used it); one method per state
taking an event (Quake / Source style: no enum, so no names for the scene file, Inspector or save
data); a node per state (a node per state per enemy).

**As a property it is its enum.** The registry treats any member with a `PropertyValue` type and
`propertyValue()` / `setPropertyValue()` as a property of that type (`registry::detail::ValueStandIn`),
so `registry.h` doesn't know StateMachine. Before the first `process()` a set value is the starting
state (the scene file's and the Inspector's), afterwards it is a `change()`; reading gives the
current state (`--print Enemy1:brain`). dlscript writes the enum's `DL_ENUM` (see Scripts).

**Decided with the owner:** (2026-12-19) a helper the script owns, not a node per state; changes
wait for the machine's `process()`; pushing doesn't exit and popping doesn't re-enter; menus join
F11's focus scopes by convention (a window's state shows it on enter and hides it on exit; with
`closeOnCancel` off, the window's `cancelled` pops). (2026-12-21) states are found by method name,
with clear build errors and the convention first in the docs. **Left out:** nothing exits the
current state when the owner leaves the tree (the owner's `onExitTree` can call what it needs).

Shown in `examples/showcase`: `chase`'s three `ChaseEnemy`s guard a post, chase the player who comes
within `sightRange`, give up past `giveUpRange` and walk back (tinted by state; Enemy1's scene file
starts it in Chase), replay `replays/chase_guards.txt`; `camp`'s windows are a pushdown machine of
depth 3 (`replays/camp_windows.txt` ends as in F11). melonDS, `chase_guards`, two runs: process at
most 401 µs and 238 µs in the worst second, for the scene's three enemies with their agents; the
second run counted 1 dropped frame whose slowest frame took 5.6 ms of the 16.7 ms, so the drop
came from outside the game's work (the PC was busy building).

## The Remote tree (F12b, 2026-12-21; plan in docs/game-features-plan.md)

The Remote tree shows the running game in the editor during Play on the PC host, as Godot's Remote tab
does. While the game runs, the Scene panel has two tabs. Local is the scene file. Remote holds the
game's trees as they are now, the main engine's and the sub engine's, nodes made at run time
included (`chase`'s `Walls`, built from the map). Clicking a remote node gives the Inspector its
live values: every property the registry has a getter for, grouped by class as for a scene node,
refreshed up to ten times a second. A state machine shows its current state (`brain: Chase`).

An edit in the Remote Inspector goes straight to the game, through the property's registry setter.
It has no undo, nothing is saved, and the edit ends with Play. Plain values can be edited: numbers,
bools, angles, vectors, enums (a state machine included), colours and text. Resources, node paths
and a RichTextLabel's text show greyed, because the engine resolves or bakes them when a scene loads.
A refused value ("expected [x, y]") shows at the top of the Inspector until the next edit.

The link is the PC host's stdin and stdout. Play starts the host with `--remote`. A thread in the host
(`pc_tools/remote_link`) reads one JSON request a line from stdin. The frame loop answers between frames
(the `answerEditor` hook, also called while F6 holds the game), so nodes are only touched on the game's
thread. Each answer is one stdout line that starts with ASCII's record separator (0x1E). GameRunner sends
those lines to `RemoteScene` and keeps them out of Output. The messages are listed in
`pc_tools/remote_messages.h`. A node's id is its address in the host. The game finds the node by walking
its trees, so an id whose node was freed answers "gone". The editor's `RemoteScene` asks again only once
the last answer is in, at most every 500 ms for the tree and every 100 ms for the selected node, and only
while the Remote tab shows, so a paused or slow game is never flooded. Values use the scene file's form in both
directions: `asset_pipeline/scenes/property_json` (moved out of the converter) writes them, and
`remote_answers` parses them as the converter does. The Remote Inspector reuses the Inspector's
PropertyEditor fields.

**Decided with the owner:** (2026-12-19) a live Inspector rather than logging state changes;
(2026-12-21) the tree and live edits, as Godot's Remote tab; the PC host only; pipes rather than a
local socket (no port, no firewall prompt, no new socket code in the host; the message format leaves
the transport out, so a DSi over the Wi-Fi debug link could answer the same messages later); plain
values editable, resources read-only. **Left out:** the DSi and melonDS (a later piece, first a test of
the debug link through melonDS's emulated Wi-Fi); selecting a node in the game's window; a drag
reaches the game when it ends, not while it moves.

## Stylus gestures (F2, 2026-12-17; plan in docs/game-features-plan.md)

`input::gestures()` gives what the stylus did this frame: `tap`, `doubleTap`, `longPress`,
`dragStarted` / `dragging` / `dragEnded` (with `deltaX/Y` since the last frame and `offsetX/Y()` from
where the touch began) and `flick` (with `flickVelocity`, pixels per second). The recognizer
(`core/input/gesture_recognizer.h`) is plain state fed one `Touch` a frame by `input::update`, so gameplay
code without a Control can use it and tests feed it touch lists. A Control receives the same value
through its `guiInput` signal (`GuiInput`): the control the stylus first came down on gets it every frame
something happens, also after a drag leaves its box (F3's drag-scrolled list needs that), and on a
release before its `engineTouchReleased`, so a tap arrives ahead of a Button's press.

**Decided with the owner (2026-12-17):**
- The recognizer is in `core/input`, the delivery in the GUI layer, as above.
- Every tap fires on release, at once; the second of a double tap also sets `doubleTap`. Making a
  single tap wait out the double-tap window would make every tap 0.3 s late; a game that wants them
  exclusive checks for itself. A third tap starts a new pair.
- Thresholds (`input::GestureSettings`): project defaults in input.json's `"gestures"` object (keys are the
  field names; the editor's Project Settings > Input map shows them; `gestures` is no longer a valid
  action name), changed at run time with `input::setGestureSettings()`. Times are seconds (`fx12`)
  counted as whole frames, as F1's Timer. Defaults, to be checked on the DSi: dead zone 4 px, tap
  0.25 s, double tap 0.3 s within 16 px, long press 0.5 s, flick 240 px/s.

How it decides: a touch stays a press until the stylus is farther than the dead zone from where it
began (a drag), or still for the long-press time (a long press, which can still become a drag; no tap
follows it). The dead zone is measured from the touch's start, so jitter around a still stylus never
starts a drag; once a drag has begun every pixel counts. The flick speed is measured over the last
4 held frames before the release, compared in whole pixels (a speed squared overflows `fx12`). A mute (a
transition's "out") forgets the touch in progress without reporting its end, so no flick fires as a
scene leaves.

Replay scripts move the stylus with `touch X Y -> X Y` (a straight line from the range's first frame to
its last); `examples/showcase/replays/skim_gestures.txt` gives the skim scene one of each gesture.

## Paths (F4, 2026-12-18; plan in docs/game-features-plan.md)

`Path2D` and `Path3D` (`nodes/2d/paths/`, `nodes/3d/paths/`) hold a chain of cubic Bezier segments:
`points`, and per point an `inHandles` and an `outHandles` entry relative to it (zero: a straight
line); `closed` adds a segment from the last point back to the first, for loops with no seam. `PathFollow2D` / `PathFollow3D`, their children, place themselves `progress` units along the
curve, with `loop` (wrap at the ends; the stored progress is kept wrapped, so `progress += speed` never
overflows) and `rotates` (2D: rotation 0 faces right; 3D: forward (-z) along the curve, up leaning to
`up`, kept as it was where the curve runs along `up`). Both are set in `propagate()`, which runs after
every `process()`, so a script or tween that moves `progress` moves the follower the same frame; setting
the follower's position or rotation yourself has no effect.

`EvenlySpacedCurve<V, Capacity>` (`core/math/geometry/evenly_spaced_curve.h`, for Vector2 and Vector3)
does the work: it walks each segment in t steps (one per `bakeInterval` of the control polygon's length,
1 to 64), measures that polyline, and places up to 128 points at equal distances on it. A follower's
place is then one division (distance / spacing) and a blend of two neighbours. Equal t steps would move
a follower faster where the handles are far apart.

**Decided with the owner (2026-12-18):**
- Bezier segments with handles, as Godot; 2D and 3D in one piece, sharing the curve code.
- The DS samples the curve, not the build: a property record's size is one byte, too small for a
  sampled table, and scripts can then build paths (`addPoint`, `clearPoints`). A path samples itself
  the first time it is used after a change, and in `engineEnterTree`, so a scene's paths are sampled as
  it loads.
- Storage is fixed per node, no allocation: 31 points per Path2D (one `PointList`), 21 per Path3D (a new
  property type, `Point3List`: 1 + 12 bytes a point), and 128 samples each; about 1.8 KB and 2.3 KB of
  the scene memory. A curve longer than 127 x `bakeInterval` gets wider spacing.

Costs, measured in melonDS (2026-12-18, best of 8): sampling the platformer bat's oval (4 segments, 128
samples) takes 1.7 ms; the worst case, 31 points zigzagging 300 px with long handles (30 segments at 64
t steps), 34 ms, two frames, so a script that builds a long path mid-game stalls. Following costs 4 µs a
follower a frame (positionAt). Sampling walks each segment twice (measure, then place); forward
differencing and one pass would cut it if a game needs paths built during play.

The editor draws every path from the engine's samples (what the game follows). The 2D canvas's
`PathGizmo` and the 3D view's `PathTool3D` edit the selected one: drag a point or a handle, Shift+drag a
point to pull out mirrored handles, Ctrl+click to add a point at the end, right-click to remove a point
or zero a handle. In 3D a drag moves in the plane facing the camera through where the handle was.
Examples: the platformer's bat (`examples/platformer/source/bat.h`), the cube example's rail scene.

## 2D particles (F5, 2026-12-19; plan in docs/game-features-plan.md)

`Particles2D` (`nodes/2d/particles/`) is a `Sprite2D` drawn once per living particle. Its texture,
screens and VRAM references are Sprite2D's; the Renderer's `collect` adds one unturned, unscaled sprite
per particle, at its offset from the node, in place of the node's own. `ParticleEmitter2D` keeps up to
64 particles in an array inside the node, oldest first, and moves them in `engineProcess` (public as
`advance()` for the editor). Emission runs in cycles one `lifetime` long, as in Godot: `amount`
particles a cycle, spread over it or all at its start (`explosive`), at most `amount` alive. `oneShot`
runs one cycle, turns `emitting` off, and `finished` follows the last particle's death.

**Decided with the owner (2026-12-19):**
- The settings are the node's properties (amount, lifetime, emission shape, direction and spread,
  speed, gravity, drag, frames), edited in the Inspector. Particles3D's effect files and their curves
  aren't used: hardware sprites can't draw most of what the curves describe.
- The frames carry the look over a life. With `frameRate` 0 a particle plays the texture's frames once
  from birth to death, so a strip that shrinks or thins out makes particles that shrink or fade. No
  per-particle scale, rotation or alpha: those would take the screen's 32 matrices or bitmap sprites.

Each living particle is one of the screen's 128 sprites, shared with everything else; past that the
farthest back are dropped and counted, as for any sprite. On the screen showing 3D, a particle past the
128th becomes a quad like any `drawAs` Auto sprite; quads now honour a sprite's offset from its node
(nine-patch pieces had the same gap, but never take the quad path).

Costs, measured in melonDS (2026-12-19) with 64 particles alive against the same scene not emitting:
moving them takes 92 µs a frame (1.4 µs a particle); drawing them adds about 1.15 ms, of which
`buildScreen` takes 690 µs (about 10.7 µs a sprite, the same for any Sprite2D), `collect` 325 µs and the
sort 150 µs. Two changes came from the measurement. `collect` builds the first particle's entry through
the usual checks and copies it for the rest, since `drawnModulate()` costs several software divisions a
call (1.05 ms before). The sort orders 8-byte (key, index) records instead of the 56-byte entries, which
took 680 µs for 64 particles and speeds up every scene with many sprites.

The editor's canvas preview runs no `process()`, so the Inspector has a Play button
(`editor/canvas/preview/particles_preview.h`) that advances the selected node by the editor's clock. It
keeps playing when the scene is rebuilt, so a value changed in the Inspector shows at once; a one-shot
fires again half a second after its last particle dies. `ParticlesGizmo` draws the emission rectangle
or circle and the direction with its spread; handles turn the direction and size the shape. Example:
the platformer's walker kicks up dust, and each coin bursts into sparks and frees itself on `finished`
(`examples/platformer/replays/particles.txt`; the two strips are built in `source/particle_art.h`).

## Dialogue (2026-12-13; plan and state in docs/dialogue-plan.md)

- **Built (D1, 2026-12-13): ink stories in the build.** Writers use ink, inkle's language. inkcpp,
  a C++ runtime for it, is vendored in `third_party/inkcpp/` (its README lists the local changes:
  three bug fixes, the crash screen for its checks, run-time strings in a fixed block, and the
  limits as `DL_INK_*` settings a game can raise, with measured defaults). Playing a story allocates
  nothing; its storage, about 20 KB on the ARM9, is made with its globals and runner. The runtime is in
  every ROM's and PC host's link, and the linker drops it from a game that plays no story (the
  showcase's code is the same size to the byte). Each `dialogue/NAME.ink` directly in the folder is
  a story; files in subfolders are parts that stories INCLUDE. duality.mk runs inklecate (inkle's
  compiler, a .NET program in `toolchain/inklecate/`, not in git) to JSON, then `tools/dlstory`
  (inkcpp's compiler, built once into `build/tools/`) to `build/nitrofs/dialogue/NAME.bin`. Any
  `.ink` change recompiles every story; a deleted story leaves the ROM's files. A broken story stops
  the build with inklecate's message. Tests: tests/third_party/test_inkcpp.cpp (a story played
  through, a full fixed limit, no allocation during play, the string block). Not yet: inklecate in the full zips, inklecate's
  errors in the editor's Output panel (D5).
- **Built (D2 text, 2026-12-17): `RichTextLabel`.** A `Label` (it derives from it, in
  `nodes/2d/text/` with Label) with its own buffer (`DL_RICH_TEXT_LENGTH`, 255 bytes), lines that
  wrap at a `width`, `lineSpacing`, and a reveal (`revealSpeed` characters a second,
  `visibleCharacters`, `skipReveal()`, signals `characterRevealed`, `revealEvent(name)`,
  `revealFinished`). Decisions (owner, 2026-12-17):
  - **A node of its own**, not more Label properties: Label stays small (128 of them, 47 bytes each).
  - **Markup is baked on the PC.** BBCode-style tags (`[color]`, `[wait]`, `[speed]`, `[event]`,
    `[lb]`/`[rb]`) become codes below 0x20 (`render/text/markup_codes.h`), by the scene converter for a
    RichTextLabel's `text` and by dlstory for an ink story's text (not its tags). A bad tag is a build
    error; the DS never parses a tag. Text set from code isn't read for markup.
  - **Markup colours cost bitmap colours.** A palette covers an 8x8 cell, and letters of two
    colours share cells, so each text palette keeps `DL_MARKUP_COLORS` (default 3, at most 12) more
    entries, 16p+4 on, after its outline (2) and ink (3). Bitmaps keep 224 - 15 x that (179 by
    default); the art converter checks each bitmap against the project's value (`setMarkupColors`,
    set by dlscene and the editor from project.json). A letter's ink replaces what's under it; its outline fills only empty pixels.
  - **Layout before the reveal.** Lines are worked out when the text, font or width change
    (`render/text/text_lines.h`), so a word never moves mid-reveal. A reveal draws only the new
    characters and uploads only the tile rows they touch.
  Tests: tests/nodes/2d/test_rich_text_label.cpp, and the ink story `tests/data/dialogue/markup.ink`.
- **Built (D2 frames, 2026-12-18): `NinePatchRect` and `ScreenAnchor2D`** (both in `nodes/gui/`).
  Decisions (owner, 2026-12-17):
  - **A frame is hardware sprites**, one per piece, not an image layer (add that only if a game runs
    short of sprites). An image's import settings give `"ninePatch": [left, top, right, bottom]`,
    each 8, 16 or 32, so every corner is a sprite size.
  - **Edges and centre repeat, never stretch, and cover a length exactly.** A sprite is at most 64
    long, and 64 only when 32 thick, so the converter stores each edge and the centre as pieces of
    every legal length (64, 32, 16, 8), each repeating that part of the image from its start, and
    the renderer covers a length longest first (208 = 3 x 64 + 16). A box's sides round down to
    multiples of 8. A seam shows only where a pattern longer than 8 pixels meets a piece start.
    A 240x64 box with 16-pixel margins takes 24 of 128 sprites and 3 KB of sprite VRAM.
  - `render/textures/nine_patch.h` is the one place that says which piece is which size (converter,
    renderer, editor and tests all use it). A nine-patch texture's frames are its pieces, each from a
    128-byte block of its own; it has no quad form and no bitmap-sprite alpha copies (a see-through
    box uses the screen's one sprite alpha). Scale and rotation don't apply (a Control).
  - **`ScreenAnchor2D`** takes a Node2D's or Node3D's place on the screen plus an offset each frame,
    after the cameras (`SceneTree::updateCameras`), and works out its subtree again, so a bubble never
    trails by a frame. 3D targets go through `Camera3D::unprojectPosition` (Godot's name) and
    `isPositionBehind`; the anchor hides itself while the target is behind the camera. `keepOnScreen`
    holds it `screenMargin` inside the edges.
  - `nodes/gui/` passed 25 files: the box containers moved to `nodes/gui/containers/`.
  Tests: tests/render/test_nine_patch.cpp, tests/asset_pipeline/test_nine_patch_bake.cpp,
  tests/nodes/gui/test_nine_patch_rect.cpp, tests/nodes/gui/test_screen_anchor2d.cpp. Seen in the
  showcase's `talk` scene (D2b's form of the scene, since rebuilt on the D4 views): in melonDS 0
  frames dropped, render 4.8 ms worst, with a 3D box, 2 frames and a revealing line.
- **Built (D3, 2026-12-18): `DialogueRunner` and the stories the engine holds.** The node
  (`nodes/dialogue/`) plays a story and never draws: signals `lineShown(text)`, `tagged(name,
  value)` for each tag before its line (`#speaker: wizard`), `choicesOffered(count)`, `ended`;
  methods `start(knot)`, `advance()`, `choose(i)`; `tag(name)`, `choiceText(i)`, ink variables by
  name (`getInt` / `setInt`, bool, string), `save` / `restore`. The inspector picks `story` from
  the game's `dialogue/*.ink` (hint `@story`). Decisions (owner, 2026-12-18):
  - **The engine holds each story** (`duality/story/`, a layer beside audio and save):
    `story::load` reads `dialogue/NAME.bin` and makes inkcpp's globals and runner (the file plus
    about 20 KB) the first time a runner enters the tree with that name, and keeps them until
    `DialogueRunner::unloadStory`, so variables and place survive scene changes. At most
    `DL_STORIES` (default 2) at once; one runner per story in the tree. A runner entering a
    scene re-offers choices still on offer.
  - **A budgeted fetch.** A line can cost 3.6 ms on the DSi. `advance()` starts the fetch and runs
    its first slice at once; the runner goes on for at most 2 ms a frame (32 instructions between
    clock readings) until the line is complete. Nothing is fetched ahead, so variables and tags
    never run ahead of the line that shows. inkcpp got `getline_alloc_steps` for it.
  - **Saves go into the game's buffer** (a byte array in its `DL_SAVE` struct): inkcpp got
    `snapshot_into`, which writes without allocating; a 4-byte length comes first. A buffer too
    small stops on the crash screen with the size needed (a save of `familiar.ink` takes 509 bytes on
    the PC, whose header fields are 8 bytes, against 4 on the DS). `restore` makes new globals and runner
    (it allocates: call it while a scene loads) and fails on data that isn't a save of the story.
  - **Limits named.** The crash screen for a failed inkcpp check lists the `DL_INK_*` limits at
    capacity (a hook inkcpp's fail handler calls, so games without stories don't link the story
    code). The PC host's resource monitor shows each limit's use under "Stories".
  - `EXTERNAL` functions: the engine binds one set, the item functions (F10b, "Items" below), through
    `LoadedStory::useFunctions`. Games can't bind their own yet; no variable observers.
  - In ink text a markup colour is written by name (`[color=gold]`): `#` starts a tag in ink, so
    `[color=#ffe070]` is cut in two and dlstory stops the build.
  - The converter (dlscene) and the editor now link inkcpp too: they register every node type,
    DialogueRunner among them. A runner whose story file is missing (the editor's preview has none)
    stays silent and stops the game only when it is used.
  Tests: tests/nodes/dialogue/test_dialogue_runner.cpp, two more in tests/third_party/test_inkcpp.cpp
  (a sliced fetch gives the same lines; a save into a buffer restores the story). Seen in the
  showcase's `talk` scene (D3's form of the scene, played through with
  its choices and a restart): in melonDS 0 frames dropped, slowest frame 8.0 ms. Not
  yet measured on the DSi.
- **D5, the editor's Story panel** (2026-12-18, owner's choices). A double-click on a story in
  FileSystem opens it beside the scene tabs: its text on the left in a text editor, and a
  play-through on the right. First built read only (text edited outside, as scripts are,
  editor-plan 5.10); after trying it the owner chose to edit in place, since switching windows
  while testing was tiresome. The editor is ImGuiColorTextEdit (vendored, one local change: its
  colouring callback gets the line's start), coloured by our ink tokenizer; Ctrl+S saves,
  inklecate's errors are marked on their lines, and unsaved text is saved when the panel or the
  project closes or the editor quits. "Open in code editor" stays for large edits; a change made
  there is read in unless the panel has unsaved text. While the text has the keyboard the app's
  shortcuts stand down. The ink limits are a folded table (peak, now, capacity); the header
  names the fullest.
  - **The play-through runs in the editor** on the engine's own `LoadedStory`
    (`LoadedStory::openBytes`, a story outside the engine's list), so its lines, tags, choices and
    `DL_INK_*` limits are the game's; an engine stop shows as a message and the editor carries on.
  - **Compiled as the build does**: inklecate, then dlstory, into `build/editor/dialogue/` (apart from
    the game build's files). The editor builds dlstory. A save of any `.ink` in `dialogue/` compiles
    again and restarts the play-through. inklecate's errors (`ERROR: 'file' line N: ...`) are read
    as build problems: the Problems panel lists them, a click opens the file at the line.
  - **Variables and knots come from inklecate's JSON** (its `global decl` and named containers):
    inkcpp finds a global by a hash of its name and can't list them. Ints, bools and strings are shown
    and can be changed while playing; floats and lists are named, not shown.
  - **Step back restores a save** taken before each choice, not a replay, so it is exact even
    where the story uses randomness (inkcpp seeds it from the clock).
  Tests: tests/editor/project/test_story_outline.cpp, test_story_playthrough.cpp,
  tests/editor/panels/test_ink_tokens.cpp, inklecate's lines in test_build_problems.cpp.
- **D4, the dialogue views** (2026-12-19, owner's choices). Two views a game copies in and owns:
  `templates/dialogue/` holds each one's scene, script header and art, listed in `template.json`;
  the editor's Templates > Dialogue (Project > Add dialogue view until F10c) copies one into the open game (never over a file that
  exists), rescans and opens its scene (`editor/project/game_folder/view_templates.h`). No engine
  node types: the look stays the game's.
  - **DialogueBox** (bottom screen): a NinePatchRect frame, a name plate from `#speaker`, a 32x32
    portrait (a Sprite2D under Portraits named after `#portrait`, else `#speaker`, case ignored;
    without one the line takes its room), the revealing RichTextLabel and a bobbing "more" arrow.
    Choices are Button rows (Up/Down and A, or a tap); the box panics, naming the fix, if a story
    offers more choices than it has rows.
  - **SpeechBubble** (a ScreenAnchor2D script): shows only lines whose `#speaker` is its `speaker`,
    its frame sized to the whole line before the reveal (`RichTextLabel::textSize()`, new), growing
    upwards. It joins the group `bubble:NAME`; the box looks in both screens' trees and leaves such
    lines to the bubble. The bubble keeps the question showing while the box offers choices.
  - **A view names its story, not a node**: `DialogueRunner::playing(story)` (new) finds the runner
    on either screen, so a box in a bottom-screen scene serves a runner in the top one. Views look it
    up each frame and join a story already under way.
  - The press that picks a choice doesn't also skip the next line's reveal: a view ignores input in
    the frame a line or choice arrives.
  - Text labels share the text layer by 8-pixel cell rows; two labels whose rows meet in a cell row
    cut each other, so the box keeps its text on 8-pixel rows.
  Seen in the showcase's `talk` (top: 3D speaker, runner, bubble; `talk_box` below), replay
  `replays/talk_views.txt`. Tests: `textSize` in tests/nodes/2d/test_rich_text_label.cpp, `playing`
  in tests/nodes/dialogue/test_dialogue_runner.cpp, tests/editor/project/test_view_templates.cpp.

## Localization (F9, 2026-12-18; plan in docs/game-features-plan.md)

Part 1: the engine, the build and the showcase. Part 2: the editor (Strings panel, language picker,
key suggestions). Decisions (owners, 2026-12-18 and 2026-12-19) are in the plan; how they were built:

- **The string table.** `strings.csv` in the game folder: `key`, then a column per language
  (`en`, `fr`; the first is the default). dlscene's strings run (`asset_pipeline/strings/`) writes
  `build/nitrofs/strings/languages.bin` and one `CODE.bin` per language
  (`translation/string_file.h`): key hashes sorted, offsets, then the text as Latin-1 with markup
  baked. Keys aren't in the ROM: a key is found by its FNV-1a hash (binary search), and the build stops
  on two keys of one hash. An empty cell takes the first language's text, with a warning.
- **`translation::` (`duality/translation/`, a layer beside story/)**: `init()` at start-up reads the
  languages, makes one block the size of the largest table (the only allocation) and loads the
  console's language (`os::language()` as "ja", "en", "fr", ...) or the first. `setLanguage(code)` only
  asks: the main loop calls `applyLanguageChange()` at the start of the next frame, so no node reads a
  half-changed table mid-frame. `revision()` moves with each change.
- **A Label's text is the key.** `Label` keeps the key in its buffer and `shown_`, a pointer to the
  translation (any length, no copy), with the revision it was looked up at; `autoTranslate` (default
  on) turns it off. Whatever reads the text (`textBox()`, `displayedText()`) looks it up again first if
  the revision moved, so a stale pointer is never read. `SceneTree::process` gives every node
  `engineLanguageChanged()` (Label: redraw; RichTextLabel: reveal again) and then the game's
  `onLanguageChanged()`, in a pass before any `process()`. A label out of the tree catches up as it
  enters. `Node::tr(key)` for code; `format(tr("HUD_SCORE"), n)` for numbers.
- **Stories**: `dialogue/NAME.fr.ink` beside `NAME.ink`. `story::load(name, language)` takes
  `NAME.LANG.bin` when it exists; `DialogueRunner` passes the current language. A loaded story keeps its
  language: `DialogueRunner::reloadStory()` loads it again in the new one, from the start (a
  translation's state can't carry over: its string table differs).
- **Latin-1.** Fonts keep characters 32..255 (127..159 and missing letters share the '?' image); the
  line's height still comes from ASCII, so layouts don't move. Accented capitals reach above the line
  (3 px in Ark Pixel 12) and cedillas below: `TileStrip` gains `rise` and `drop`, measured with the
  text, and the strip starts that much higher and ends lower. ASCII text keeps exactly its old strip.
  The scene converter, dlstory and the strings run turn UTF-8 into Latin-1 **before** baking markup
  (a code's argument bytes go up to 255, so baked text isn't UTF-8); a character beyond Latin-1 is a
  build error naming it. dlstory hands inkcpp's compiler the JSON object (`INK_EXPOSE_JSON`) instead of
  its text, which would have to be UTF-8. The editor turns Latin-1 back into UTF-8 where it shows
  engine text (scene values, the Story panel). Text baked into a texture (`textPixels`) still clips
  at the line.
- **Checks.** The scene run reads the keys (`setStringKeys`): a Label's text shaped like a key
  (capitals, digits, '_', with a '_') that isn't one is a build error with a suggestion; other text is
  never checked.
- Showcase: `strings.csv` (English and French) for the hub menu and Talk's help line, `talk.fr.ink`;
  L switches (Menu and Talk, `source/language.h`), and Talk starts its story again in the new language
  (`onLanguageChanged` -> `reloadStory`). `replays/talk_language.txt` switches there and back: in
  melonDS (measured before Talk moved onto the D4 views) the worst second dropped 1 frame (Talk's own replay drops none), render 5.1 ms: the switch
  reads the table and the story's file and makes its inkcpp storage again in one frame. Fine from a
  menu; not something to do mid-action.
- Owners' names (`os::userName`) now keep their accented letters (`os::latin1FromUtf16` / `Utf8`).
- **The editor.** The app holds strings.csv as a `StringSheet` (`editor/project/strings/`: the
  table, snapshot undo, save), loaded with the game and again when the file changes outside (the
  watcher reports `strings`). A file the build can't parse isn't loaded: the Strings panel shows its
  errors, so it never writes over text it didn't understand. The **Strings panel**
  (`editor/panels/strings/`, a dock tab: View > Strings or a double-click on strings.csv) edits cells
  in place, with the selected row's texts below in multi-line boxes; an empty cell is marked and its
  hint is the first language's text, which the game shows there; a character beyond Latin-1 is
  marked as the build's error. Its Ctrl+Z / Ctrl+S act on the sheet while it has focus (the app's
  shortcuts stand down, as for the Story panel); it saves on Ctrl+S, Play, closing and quitting.
- **Renaming a key** (`key_rename.h`) sets "text" to the new key on every Label-typed node (by the
  catalog; an instance's root and overrides by their text alone) in the game's scenes: open scenes
  through one `CommandGroup` (undoable there), the others on disk through the same commands. The
  sheet is saved at once, so the files the build reads agree. String literals naming the old key in
  source/ are listed in the Output, never edited. An undo in the panel renames the table only.
- **The canvas's language picker.** `PreviewLanguage` (`editor/canvas/preview/`) builds the sheet's
  table, unsaved edits included, with the build's own `buildStringFiles`, and hands the files to the
  preview platform's `openRomFile` (until now always "no file"); `translation::init` and
  `setLanguage` then run as in the game. Labels translate as they enter the tree, so any change to
  the table or the language rebuilds the preview. The choice is per project in the editor's settings
  (`previewLanguage`), never in the game's files.
- **Key suggestions.** A Label's text field (Label's own `text`, found by the member's address in the
  catalog) lists the keys whose name or text contains what is typed, up to 8, in a tooltip under it;
  Tab puts the first in. Not being typed in, it shows a key's text in the canvas's language under
  it, or "not a key of strings.csv" for key-shaped text that isn't one (the build's error).
- Tests: tests/editor/project/test_string_sheet.cpp (edits, undo, save, a file refused, the rename in
  scenes and code), tests/translation/test_string_table.cpp, tests/asset_pipeline/test_string_table_builder.cpp,
  the Latin-1 glyph and strip tests in tests/nodes/2d/test_label.cpp, the translated story in
  tests/nodes/dialogue/test_dialogue_runner.cpp (`tests/data/dialogue/greeting.fr.ink`).

## Items (F10, 2026-12-19; plan in docs/game-features-plan.md)

Items are data, not nodes. A game lists its kinds of item in `data/items.json`, a data table (see
"Data tables"; until F14 it was `items.json` beside project.json, with fixed fields and a `data` object):
per item an id, and the columns `name`, `description`, `icon`, `max` and `tags` where it has them. The
tables run also writes, from that table, a list of `ItemDef`s registered at start-up
(`duality/items/item_table.h`, as input.cpp does for actions). The editor edits it in Project Settings >
Data.

`ItemBag<N>` (`duality/items/item_bag.h`) is what a player holds: up to N stacks of (item, count), in the
order first added, no heap. It is a member of the game's `DL_SAVE` struct and saves with it: DL_SAVE
accepts any type with `dlSaveBytes`, `dlSaveWrite` and `dlSaveRead` (the `SavesItself` concept in
save.h), stored as an Array32 record, so a bag may change size between versions as arrays do.

**Decided (2026-12-19):**
- A stack is saved by the hash of the item's id, not its place in the table: reordering, adding or
  removing items keeps saves. The build refuses two ids that hash alike, or one that hashes to 0. An
  item gone from items.json drops out of a bag on load; so do duplicates and bad counts.
- What varies by genre stays with the game: slots, weight, grids, equipment, shops. `tags` and the
  table's own columns (price, heal: `tables::items::potion.heal`; until F14, `data` values read with
  `ItemDef::value`) carry what those rules need; `max` (the most one bag holds) is the
  one rule in the engine, since keys and quest items need it everywhere.
- `icon` is a frame number in the game's own icon sheet, so the table needs nothing from the art run.
  `name` and `description` may be strings.csv keys (F9); a view shows them through `tr()`.
- No signals: a bag is not a node. `changes()` goes up at every change, and a view redraws when it
  differs from what it last drew.
- An id that isn't in the items table is a panic (a typo in code), not a silent 0.

Costs: a bag is 8 bytes a stack plus 16; lookups are linear over the table and the bag (tens of items,
called on events, not every frame). Example: the showcase's `satchel` scene.

`AnyItemBag` (`items/any_item_bag.h`) is a bag of any capacity: `ItemBag<N>` derives from it and only
holds the array, so code that can't be a template on N takes an `AnyItemBag &`. A copy of a bag copies
its stacks into its own array.

**Ink's item functions (F10b, 2026-12-19).** A story calls `has_item("old_key")`, `item_count("coin")`,
`give_item("potion", 2)` and `take_item("coin", 5)` (the last two return how many moved) on the bag the
game names: `runner->useItemBag(progress.items)`. Decided with the owner:
- **The bag is per story, named through its runner.** The engine-held story keeps it across scenes and
  restores until it is unloaded. A call with no bag stops on the crash screen naming `useItemBag`; so
  does an item items.json lacks, naming the story.
- **The build declares the functions.** dlscene's stories run (`asset_pipeline/stories/`) copies the whole
  `dialogue/` folder to `build/dialogue/source/` and adds to each story's copy the `EXTERNAL` lines its
  text and its INCLUDEs lack, at the end: every line keeps its number in inklecate's messages. The whole
  folder, because inklecate looks for every INCLUDE, a part's too, beside the story it compiles. A story
  played in Inky needs the lines written in, or fallback functions.
- **Item names are strings, checked at build time where written as literals.** The same run checks each
  call with a literal name (comments skipped) against items.json and reports a miss in inklecate's form
  (`ERROR: 'parts/shop.ink' line 4: ...`), so the editor's Problems panel lists it at its line. A name
  built at run time is checked when the call runs.
- **The Story panel's play-through has a scratch bag** (Bag, under the variables): counts can be edited,
  Empty clears it, Restart keeps it (to play from the top holding a key), Step back puts it as it was
  before the choice. The editor registers items.json as the engine's table (`RegisteredItemTable`) at
  each compile, and recompiles when items.json changes.
- How they are bound: story/ and items/ are sibling layers, so the functions live in
  `nodes/dialogue/story_functions.h`. `LoadedStory::useFunctions(bind, context)` calls `bind` on each
  new inkcpp runner (open, restore); the functions read the context (the bag) when called, since
  inkcpp can't unbind. They take inkcpp's (length, values) form, whose argument order is fixed (its other
  form pops them inside a call's argument list), and aren't safe to run ahead: ink runs a line past its
  end looking for glue, and a give must happen once.
Tests: tests/nodes/dialogue/test_dialogue_runner.cpp (`satchel.ink`), tests/asset_pipeline/test_story_sources.cpp,
the scratch bag in tests/editor/project/test_story_playthrough.cpp, `AnyItemBag` in tests/items/test_item_bag.cpp.
Seen in the showcase's `talk` ("A potion, please." fills the satchel scene's bag): its replay's worst
second in melonDS is the same as before, the scene's opening (1 dropped, slowest 6.1 ms).

**The inventory view (F10c, 2026-12-21).** `templates/items/` holds a view a game copies in, as the
dialogue views are: `InventoryView`, a Control and a focus scope (F11) filling the bottom screen. It
shows a bag as an 8x4 grid of 24-pixel slots on F3's ScrollContainer and GridContainer (more slots:
copy the last; the grid scrolls by rows), each slot a Button with the item's icon and, past one, its
count; two Labels under the grid name and describe the focused item. The game hands it the bag
(`useItemBag`) and gets `itemChosen(id)`; it redraws when the bag's `changes()` moves. Decided with
the owner:
- **The editor's view templates got their own menu**, Templates, with a submenu per `templates/`
  folder that has a `template.json` (its `"menu"` names the submenu), so a new folder needs no editor
  code. The dialogue views moved there from Project > Add dialogue view.
- **The game decides what choosing does.** A, or a tap on the focused slot, emits `itemChosen`; a tap
  on another slot only focuses it, so the description can be read first. B closes the view.
- **The slots' frames are one image layer** (a Background2D of the whole window), not sprites: 32
  framed slots as sprites would take 64 of a screen's 128 with their icons. Only the icons and the
  cursor are sprites.
- **The icon sheet is a PNG cut into frames** by a new import setting, `"frameSize": [16, 16]`
  (cells of 8 to 64 pixels, left to right, then top to bottom), so `icon` numbers need no Aseprite file.
Found on the way: Labels draw on the text layer in front of every image layer, so the scene under
the view must hide its own Labels while the view is open (the showcase's satchel hides its `Page`).
Seen in the showcase's `satchel` (Select opens the view) with `replays/satchel_inventory.txt`
(`build START_SCENE=satchel START_SCENE_OTHER= REPLAY=...`: the project's other start scene would take
the replay's presses). melonDS, worst second: 0 dropped, slowest frame 7.1 ms, propagate 2.5 ms (32
slots); not yet traced to the opening or to the scene's start.

## Data tables (F14a, 2026-12-21; plan in docs/game-features-plan.md)

A game's data is tables, not C++ arrays: monsters, skills, classes, level curves, and the item kinds.
Each table is a file, `data/NAME.json`, with `"columns"` (name -> type) and `"rows"` (id -> cells):

    {
      "columns": {"name": "text", "hp": "int", "speed": "fx", "drop": "ref items"},
      "rows": {
        "slime": {"name": "Slime", "hp": 12, "speed": 0.5, "drop": "potion"}
      }
    }

Types: `int` (int32_t), `fx` (fx12, written as a decimal, kept to 1/4096), `bool`, `text` (shown to
the player, or a strings.csv key read through `tr()`), `tags` (names: `row.tags.has("flying")`), `ref
TABLE` (a row of another table, written as its id, read as a pointer), `weighted TABLE` (rows of
another table with weights, one drawn at random; below). A cell a row leaves out is 0, "", false, no
tags, no row or no choices. The build's tables run (`asset_pipeline/tables/tables_converter.h`) writes
`build/tables/tables.h`, which scripts include, and `tables.cpp`, the rows. In the header each table is
a namespace with a `Row` struct and a constant per row:

    #include "tables.h"
    int hp = tables::monsters::slime.hp;                  // a misspelled row or column fails to compile
    const tables::monsters::Row *m = tables::monsters::find("bat");  // nullptr if none
    // also find(hash) (a saved row), count(), at(index) in the file's order

**Decided with the owner (2026-12-21):**
- **Typed structs, not named values.** A field read is a load, checked by the compiler; the price is
  that columns are declared. So row ids, column and table names are C++ identifiers (a letter first,
  no keywords, not `id`, `hash`, `Row`, `rows`, `find`, `count`, `at`), checked when the file is read.
- **Items are one of the tables** (`data/items.json`, moved there from items.json): its columns named
  `name`, `description`, `icon`, `max` and `tags` fill the `ItemDef`s (checked for those types and
  ranges), and any other column is the game's (`heal`). ItemDef lost `data` and `value()`.
- **Rows are saved by the hash of their id**, as items are, with the same checks.
- **One header for all tables**, so `ref` columns can point either way between tables (each `Row` is
  declared first). A change to any table rebuilds the scripts that include it.
- **dltables, not dlscene, runs it.** dlscene is linked with the game's sources, so that it knows their
  node types; once those include tables.h, dlscene can't be built before the header exists. dltables is
  the same program linked without them. The game's objects find the header through an `-I` of their
  own (a `private` target variable in duality.mk), so the engine's shared object folders, named by their
  flags, keep their names.
- The editor's Project Settings > Data shows one table at a time: its columns (a name and a type, int
  and fx converting into each other on a change, other changes emptying the column), then a grid of
  rows with an editor per type. Renaming a row renames it in other tables' `ref` cells. The build's
  problems are shown under it, as the editor sees them after each edit.

Costs: a row is its fields plus 8 bytes (id pointer, hash); `find` is a linear search over hashes, for
events, not every frame. Tests: tests/asset_pipeline/test_data_tables.cpp. Seen in the showcase's
`satchel` (`tables::items::potion.heal`).

### Weighted tables (F14b, 2026-12-21)

Encounters, loot and an enemy's choice of move are a table's rows drawn by weight. A `weighted TABLE`
cell holds `[row, weight]` pairs; `""` is a choice of nothing:

    "columns": {"encounters": "weighted monsters"},
    "rows": {"meadow": {"encounters": [["slime", 5], ["bat", 2], ["", 5]]}}

    const tables::monsters::Row *m = tables::areas::meadow.encounters.pick();  // nullptr: nothing
    m = tables::areas::meadow.encounters.pick(dungeonRandom);                   // a Random of the game's

The cell is a `WeightedRows<Row>` (`duality/core/weighted_rows.h`). A choice's chance is its weight over
the cell's total; the editor's Data tab shows each choice's percentage when the cell is hovered, and
there a cell is typed as `slime 5, bat 2, - 5`.

- **Whole-number weights**, from 1, adding up to at most 2^31 - 1; a row named twice is refused (add
  the weights). `pick()` draws one number below the total and walks the choices: integers only, so
  the DS and the PC draw the same rows from the same seed. An empty cell gives nothing without drawing.
- **`Random::game()`** (`core/random.h`) is the generator `pick()` uses: one for the program, seeded
  from the clock as the game starts (`app::start`), so each play differs. In a replay (PC `--input`,
  `--frames`, `--capture`; DS `build REPLAY=`) it keeps its fixed seed, so a replay draws the same
  each run. Named `Random::game()`, not the plan's `random::game()`: newlib's and glibc's
  `<stdlib.h>` declare a function `random()`, which a namespace of that name would clash with.
- Draws from `Random::game()` happen in the order the game asks for them. A replay stays the same
  only while the game asks in the same order: a new `pick()` earlier in a frame shifts the rest.

Costs: a choice is 8 bytes (row pointer, weight), a cell 12; `pick()` is one draw and a walk over
the choices. Tests: tests/core/test_weighted_rows.cpp and test_data_tables.cpp. Seen in the
showcase's `encounter` (data/areas.json, data/monsters.json; replays/encounter_steps.txt).

## Game flags (F15, 2026-12-21; plan in docs/game-features-plan.md)

Progress the game reads later ("boss beaten", "times the smith was visited") lives in one place that C++
and ink both read and write, instead of being split between ink variables and the save struct. Flags are
stored state; signals are events, gone once delivered.

The flags are a data table, `data/flags.json`: each row is a flag, and an optional `start` column (`int`
or `bool`) is its value before the game sets it (0 without the column). Other columns are the game's
(a note for the writer). Every flag is a whole number, so one flag is on or off and another a counter.
The tables run registers them with the engine (`duality/flags/flag_table.h`), as it registers items.

    struct Progress { GameFlags<32> flags; ItemBag<32> items; };
    DL_SAVE(Progress, flags, items)
    inline Progress progress;

    DialogueRunner::useGameFlags(progress.flags);         // once, before a story uses a flag
    progress.flags.set(tables::flags::boss_beaten);        // a misspelled flag fails to compile
    if (progress.flags.isSet(tables::flags::boss_beaten)) ...
    progress.flags.add(tables::flags::smith_visits);       // returns the new value

In ink, with the same names: `get_flag("boss_beaten")`, `set_flag("boss_beaten", true)` and
`add_flag("smith_visits", 1)`. The build declares them in every story with the item functions and checks
names written as literals against data/flags.json.

**Decided (2026-12-21):**
- **ink calls functions; the flags aren't ink variables.** There is one copy of each value, in the
  game's save data, so nothing has to be kept in step.
- **One set of flags per game**, named once (`DialogueRunner::useGameFlags`), not per runner as bags
  are: a game may have several bags but has one progress.
- **`GameFlags<N>` holds only the flags that differ from their start**, as (hash, value) pairs like an
  `ItemBag`'s stacks. So it needs no table when it is constructed (a global's constructor may run before
  the generated registration), a flag set back to its start frees its slot, and a save keeps working
  when a flag's start changes. N is how many may differ at once; the number of rows in data/flags.json is
  always enough. A full GameFlags stops the game rather than losing progress.
- **The flags table is a data table**, so the editor's Data tab edits it (a new table named `flags`
  starts with a `start` column) and rows are compile-checked names in C++.

Costs: 8 bytes of RAM and save per slot of N; `get` is a linear search over the changed flags and then
the table, for events, not every frame. The Story panel plays a story on scratch flags (its Flags
section, kept by Restart, undone by Step back). Tests: tests/flags/test_game_flags.cpp, the flag cases in
test_data_tables, test_story_sources, test_dialogue_runner and test_story_playthrough. Seen in the
showcase's `talk` (`replays/talk_flags.txt`: ink counts a potion, a save, a second ask, a load).

## Portable Linux builds (2026-12-21)

A Linux release starts on Ubuntu 22.04 and newer distributions with nothing installed but `g++` and
`make`. A program linked on one system runs only where glibc (the C library) is the same age or newer,
so the release is built on the oldest system it supports. Every ROM build also compiles the converter
(dlscene) with the game's scripts, so a PC C++ compiler is needed even for a DS-only game. Ubuntu
22.04's GCC 11 compiles all the engine's PC code.

The steps:

1. Done: no `#embed`. The monitor's IBM Plex fonts are compiled in as arrays that `tools/embed_bytes`
   writes into the build folder, in editor.mk and in duality.mk's PC host.
2. Done: SDL3 from `third_party/sdl3`, linked statically into the editor and the PC host on Linux
   (`third_party/sdl3/sdl3.mk`, which CMake runs once into build/sdl3/). SDL3 opens X11, Wayland and
   the sound servers with `dlopen` when it starts, so the static copy still uses the system's own; the
   editor needs only libc and libm. The release zip carries build/sdl3/libSDL3.a, so a user's PC host
   build needs neither CMake nor the X11 headers. Windows and macOS keep their package's SDL3
   (`SDL3_FROM=system`, which Linux can choose too).
3. Done: CI's Linux job runs in an Ubuntu 22.04 container (GCC 11, glibc 2.35), so the release editor
   and libSDL3.a run there and on anything newer. The full-zip job unzips the release on a stock Ubuntu
   runner, starts the editor offscreen and builds and runs a PC host with the runner's g++.

**Decided (2026-12-21):**
- The fonts are generated arrays, the method used before C23 added `#embed`. Keeping `#embed` would have
  meant building the release editor with a recent clang (`zig c++`) aimed at an old glibc: one more
  tool in CI, and an editor that still couldn't be built from source on GCC 11.
- SDL3's source is committed, trimmed to what the build reads (34 MB, about twice the rest of
  third_party/), so builds work offline and the code is in review like other vendored code. A script that
  downloaded a pinned archive would have kept the repository small and made the first build need the
  network.
- The floor is Ubuntu 22.04 (Debian 12, Fedora 36 and later have newer glibc). It is the system the
  owner tests on, and its build was checked on a real 22.04 machine. AlmaLinux 8 (glibc 2.28) would
  also have covered Ubuntu 20.04 and Debian 11, at the cost of GCC from gcc-toolset, older Wayland and
  xkbcommon than SDL3 may accept, and no machine to test the build on.
- The release zips carry the editor built as published software usually is: `PROFILE=release` in
  editor.mk (`-O2`, no UBSan, in build/editor-release/), stripped of its debug info by
  `tools/package_release.sh`. Debug info was 93% of the Linux editor's 211 MB, and nothing reads it at
  run time. Local builds keep the development profile (`-O1`, debug info, UBSan traps), which stops at
  undefined behaviour while duality is young. A crash in a released editor can't be traced to source
  lines from the user's copy; docs/crash-reports-plan.md adds a crash report and keeps the unstripped
  editor of each release to read it.
- A compiler for the PC side is not bundled yet. Most Linux machines used for development have `g++`
  and `make`. Bundling one would add about 50 to 80 MB to the full zip.

Code: `tools/embed_bytes/`, `third_party/sdl3/sdl3.mk`, `duality/pc_tools/monitor/monitor_style.cpp`,
editor.mk, duality.mk, `tools/package_release.sh`.

## Message log (F16, 2026-12-21; plan in docs/game-features-plan.md)

RPGs, roguelikes and tactics games report one line after another ("The slime takes 12 damage."), each
waiting for a button or moving on by itself. `MessageLog` (`nodes/2d/text/message_log.h`) does this for
them. Its Label children are its lines, top to bottom. A posted line appears on the last one, and the
older lines move up one Label.

    log->post("DUEL_HERO_ATTACKS");                   // a key: its Label translates it
    log->postFormat(tr("DUEL_SLIME_HIT"), 12);         // formatted now, as Label::format
    co_await log->idle;                                // every line shown and done with

**Decided (2026-12-21):**
- **The lines are Label children**, so the scene file and the editor set each line's position, font and
  colour (the template dims older lines). Scrolling copies each Label's text to the one above. A
  Label keeps a key as its text, so moved lines still follow a language change.
- **`post` takes text as is, `postFormat` formats when called**, as `Label::setText` and
  `Label::format` do. The caller writes `tr()`, so the compiler checks literal formats. A formatted line
  keeps its first language: languages change from a menu, not mid-battle.
- **One line at a time.** Wait mode: each line waits for `nextAction` (default `ui_accept`).
  Auto mode: each line stays `lineSeconds`, counted in whole frames as Timer counts them. `idle` fires when
  the last line is done and nothing is queued. A line doesn't count the frame it appeared on, so the
  press that moved the previous line on, or that the game answered by posting, doesn't skip it. `advance`
  may change between lines: the showcase's hero turns wait, the slime's run by themselves.
- **A fixed queue of 16 lines in the node** (16 x 48 bytes): no heap. One more stops the game with a
  message naming the log. A turn posts a few lines and waits for `idle`.

`co_await log->idle` waits for the next emit, so await it right after posting; `isIdle()` tells whether
there is anything to wait for. The view template `templates/messages/` (Templates > Messages > Message
log): a frame with three lines and a bobbing arrow while a line waits (`MessageLogBox`, found by the
names Log and More). Tests: tests/nodes/2d/test_message_log.cpp. Seen in the showcase's `duel`, which
instances the template (`replays/duel_fight.txt`). melonDS, the worst second of the duel replay: 0
dropped, process 33 µs, tweens 23 µs, slowest frame 3.35 ms.

## Crash reports (R1 to R3, 2026-12-21; plan in docs/crash-reports-plan.md)

The editor writes every line the Output panel shows to `build/logs/editor.log` in the duality folder
(`editor/output_log/log_file.h`), each with its time and level, flushed as it is written. The decisions
(the plan's 1, 2 and 4, as recommended):

- The logs stay inside the duality folder, beside the editor's own `build/editor/`. The full zip writes
  nothing outside its folder, and deleting the folder removes them.
- At each start the old logs move along: `editor.log` becomes `editor.1.log`, up to `editor.4.log`, and the
  oldest goes. A crash often shows only at the next start, so the session before it must survive.
- The log's first line names the build: `git describe --always --dirty`, compiled in by editor.mk
  (`editor/app/editor_version.h`; `unknown` outside a git checkout). Help shows it too, under
  Open logs folder. On Windows `tools/editor.cmd` asks git and passes the answer in as `DL_VERSION`,
  because the MSYS2 login shell that runs make doesn't see the Windows PATH, where git is.

The log opens before SDL starts, so SDL_Init's failure is in it too. A folder that can't be written
leaves the editor running, with a warning in the Output panel. A second editor started while one runs
can't move the first one's `editor.log` (Windows keeps an open file in place), so both append to it.

**The crash handler (R2).** Right after the log opens, the editor installs a handler for hard crashes
(`duality/platform/pc/crash_report/crash_handler.h`): `sigaction` for SIGSEGV, SIGILL, SIGFPE, SIGBUS and
SIGABRT on Linux and macOS, on a stack of its own (`sigaltstack`) so a stack overflow is caught too;
`SetUnhandledExceptionFilter` and SIGABRT on Windows. The handler writes
`build/crash-reports/editor-DATE-TIME.txt`: the crash, the instruction's address, the address it touched,
the load address, the return addresses, the version, then the log's last 4 KB. The decisions:

- Reports stay on the machine (the plan's decision 3). The next start offers the newest report once
  (`last-shown.txt` remembers it), with the GitHub issues address and a note that it holds paths.
- The report is named for the session's start and made only when a crash happens, so a session
  without a crash leaves no file. Its "seconds after start" line gives the crash's time.
- The handler uses only system calls on buffers prepared at start (`CrashText` formats numbers
  itself): the crashed thread may hold the heap's or stdio's lock. Then the program ends as it would
  have: on Linux the signal is raised again with the default action; on Windows the filter returns
  EXCEPTION_EXECUTE_HANDLER, which ends the program without Windows' crash dialog.
- On Windows the return addresses come from unwinding the crash's own registers with the tables GCC
  writes into every x86-64 program (`RtlVirtualUnwind`), not from `CaptureStackBackTrace` inside the
  handler: the first frame is then the crashed function, not the handler.
- The PC host has the same handler with no report file: the report goes to the terminal (and to
  the Output panel when the editor's Play ran it), and its message box stays. `core::panic` now ends
  with exit code 3 instead of `abort()`, which the handler would report as a crash.

**Release symbols (R3).** Each release keeps its unstripped editor in `duality-NAME-symbols.zip`
(`tools/package_release.sh`), attached to the GitHub release but not in the users' zips. A report from a
user becomes source lines with `tools/crash_lines.sh REPORT EDITOR`:
- Linux: `addr2line` on `address - load address` (the editor is a position-independent executable).
  Windows: `address - load address + ImageBase`, the file's preferred base (`objdump -p`, 0x140000000),
  because MinGW's `addr2line` takes the file's own addresses. macOS: `atos -l LOAD` on the `.dSYM`,
  which `dsymutil` builds at packing time (Apple's linker leaves debug info in the object files).
- 1 is taken off every address but the crash's own: a return address points after its call, sometimes
  at the next line.
- The tool warns when the editor doesn't contain the report's version string: another build's editor
  gives wrong lines that look right.
- `tools/crash_test.sh EDITOR SYMBOLS` crashes the stripped editor and needs `crashTestNullWrite` in the
  lines its report gives. CI runs it on each system's zip (macOS without failing the build, until it is
  checked on a Mac); `unix-full` still runs the R2 check on the installed full zip.

## The DSi's power button (C2, 2026-12-22; plan in docs/console-plan.md)

A press of the DSi's power button gives the game a last chance to save. The DS has a power switch
that cuts power at once, so this is DSi only.

- **Where the press comes from.** The power chip (its MCU) raises an I2C interrupt on the ARM7, and
  MCU register 0x10 says which press: bit 0 a short one (reset), bit 1 a held one (power off).
  libnds' handler acts on it at once. Duality's ARM7 (`duality/platform/nds/arm7/`) installs its own
  handler in its place, sends the ARM9 one message (`DL_FIFO_POWER_BUTTON`) and waits.
- **When the handler goes in.** Only when the ARM9 asks (`DL_DSI_TAKE_POWER_BUTTON`): a release
  build on its first frame, a debug build once its link has joined Wi-Fi. Installed at start-up, it
  kept Wi-Fi from ever joining on the DSi (three runs, 2026-12-22; the same build without it joined in
  9 s). Why is not known; the handler only reads the register libnds' own one reads. In a debug build
  a press before Wi-Fi has joined resets at once, as without C2.
- **The game's side**, decided 2026-12-22: a node callback, `onPowerButton()`, like the lid's
  `onPaused()`, not a flag that saves a `DL_SAVE` struct by itself (the engine can't tell whether the
  game's data is worth keeping at that moment) and not a signal on `os::` (signals live in the node
  layer, above `os::`). The press takes the lid's path: `RawInput::powerPressed`, `app.cpp`,
  `SceneStage::notifyPowerButton`. A transition's input muting doesn't hide it.
- **The reset.** At the end of that frame the app calls `platform::powerButtonHandled()`, which
  answers the ARM7 (`DL_DSI_POWER_SAVED`). The ARM7 then does what libnds would have done: a short
  press ends its main loop, and `_exit` returns to the loader (TWiLight Menu++, hbmenu, dlrun in a
  debug build) or restarts the console; a held press powers off. If no answer comes within 3 s (the
  ARM9 crashed or loops), the ARM7 acts anyway.
- **Which builds.** Every build with duality's ARM7 program: `DSI_SYSTEM := 1`, which `CONSOLE := DSi`
  now sets. A `CONSOLE := DS` ROM without it runs BlocksDS' prebuilt ARM7 on a DSi, which resets at
  once.
- **PC host:** F8 presses it; after the frame the host quits.
- **Seen on the DSi** (2026-12-22, a showcase debug build, `CONSOLE := DSi` + `DEBUG=1`): Wi-Fi
  joins, a tap logs "power button: every node has had onPowerButton()" to the watching PC, and the
  console returns to dlrun.
- **Measured on a DSi** (C2 step 4): after a tap the chip waits for the ARM7 (28 s and more); a
  held press reads 0x02 and the chip cuts power 3.3 s later whatever the ARM7 does. A 4 KB save takes
  15-23 ms, so both leave the game ample time. Bit 3 (0x08) arrives first, when the button goes down;
  nothing uses it yet.

## Rules that keep a 3DS port possible

1. Nodes describe what to draw; the renderer decides how.
2. Screen layout is configuration, not constants.
3. Everything below `nodes/` can be replaced. A 3DS port adds `render/ctr` (sprites as
   GPU-drawn rectangles via citro2d) and `platform/ctr`; core, scenes, editor and game code
   are reused.

## Roadmap

| Step | Delivers | Done when |
|---|---|---|
| 1a | `Vector2`, `Transform2D`, asserts, `BumpAllocator` | Compile-time tests pass; running out of memory shows the crash screen |
| 1b | `Node` / `Node2D` / `Sprite2D`, `SceneTree`; scenes written in C++ | Demo as a node tree: a parent sprite with a child orbiting it, on both screens |
| 1b+ | Run-time tests on the PC, hardware-free `core/` (own trig table, `intrinsics.h`), `CLAUDE.md` | `tools\test.cmd` passes; the PC build fails if `core/` or `scene/` includes libnds |
| 1c | `platform/nds`, renderer, `DisplayState`, textures | No hand-written OAM in the demo; matrix sharing and auto double size visible on the overlay. Done: 10 sprites share 2 matrices, engine ~5% of a frame |
| 1d | Registry, properties, binary scenes, converter, `START_SCENE` | Demo scene loaded from JSON. Done: the node_tree demo is a scene file; 66 PC tests |
| 2 | PC host | Same demo in an SDL window; editing the JSON reloads it live. 2a done: `build pc` / `run pc` show the demo like melonDS. 2b done: saving a scene file reloads it; errors shown over the game; F5 restarts the scene. 2c done: VS Code F5 debugs the PC host with gdb (`build pc DEBUG=1`); UBSan (trap mode) in every PC build and the tests |
| 4a | `Random` (PCG32), `queueFree`, `ScenePool` (scene files instanced into slots in scene memory), `Scene` property type | Tests; instances spawned and freed on DS and PC. Done: `examples/catcher` spawns falling fruit; 65 µs per 2-node spawn on the DS (melonDS), 216 B per slot; 86 PC tests |
| 4b | Signals: `Signal<Args...>`, connection pool, lifetime, `DL_SIGNAL` / `DL_METHOD`, `"connections"` in scene files | Tests, including disconnection when either end is destroyed. Done: Catcher counts `missed` fruit through a signal; 97 PC tests |
| 4c | `CollisionObject2D` + `Area2D` (circle / axis-aligned rect, layer / mask), overlap pass emitting `areaEntered` / `areaExited`, outlines on the PC | Tests on overlap maths and enter/exit order. Done: Catcher's fruit and paddle are areas, catches counted on DS and PC, F2 shows shapes; 106 PC tests |
| 4d | `examples/catcher`, the first game | Playable in melonDS and the PC host. Done: 3 lives, game over, Start/tap restarts (scene change), best score kept across restarts, difficulty rises every 5 catches, Select shows engine statistics |
| 5a | Background layers in `DisplayState` and the PC host; font tiles; debug text on the engine's own BG0 (libnds console removed) | Debug text looks the same on DS and PC; PC pixel tests of the layer. Done: both examples on DS and PC, text in front of sprites; 110 PC tests |
| 5b | Fonts from BDF (styles baked in), `Label` drawing into tile strips, `String` / `Color` property types, palette and tile accounting | Tests on BDF parsing, baked styles, alignment, strips and the map, palette and tile counts. Done: node_tree shows three labels on DS and PC; 122 PC tests |
| 5c | Catcher's score, lives and game over as Labels | Outlined variable-width HUD on DS and PC; strip redraw and map build measured. Done: 99 µs/frame for 7 labels, ~150 µs per redraw |
| 6a | Art converter (Aseprite + PNG, recursive `ARTDIR`, path names), 4bpp/8bpp, extended palettes, palette slots, PC host support | Tests on conversion (flattening, alpha, palettes, padding, tiles) and slot counting; an example with the owner's sprites, 4bpp and 8bpp, on DS and PC. Done: `examples/gallery`; 144 PC tests |
| 6b | Frames and animations (tags or layers), `Sprite2D.frame`, `AnimatedSprite2D` | The robot's Idle / Walk / Jump play on DS and PC; tests on duration conversion and the per-file rules. Done: gallery robot; 151 PC tests |
| 6c | Screen-sized images on BG2/BG3 | A 256×192 background from an `.aseprite` file behind the sprites. Done: `Background2D`, any size (distinct tiles ≤ 1023), clipped and scrolled; gallery on DS and PC; 163 PC tests |
| 7a | Maxmod on DS (ARM7 core, `libmm9`) and headless on PC (SDL3); `sounds/` with WAV and modules through `mmutil`; the bank in the ROM; `audio::play`, `playMusic` / `stopMusic` with fades | Catcher plays music and a catch sound in melonDS and the PC host. Done: Catcher's music, catch, miss and game-over jingle; OGG decoding and resampling came forward from 7b (all test sounds are OGG); 171 PC tests |
| 7b | MP3 decoding; per-file checks and messages (OGG, mono and resampling done in 7a) | An MP3 effect plays; tests |
| 7c | `AudioStreamPlayer` (properties incl. `fade`, `jingle`; `finished`; stops on leaving the tree); `Sound` property type; jingles with ducking | Catcher's music and game-over jingle are nodes in its scene files. Done: 177 PC tests |
| 8a | `ScreenEffects` in `DisplayState` (brightness, colour effect, mosaic); DS registers; PC display emulator; `screen::` API | Pixel tests per stage; Catcher dims its playfield at game over. Done: 183 PC tests |
| 8b | `changeScene(name, Transition)`: fade (black/white) and mosaic; input muted during "out", music faded; repeated requests | Tests on phases and timing; Catcher's restart fades on DS and PC. Done: 191 PC tests |
| 8c | Iris and wipe: cover tables, HBlank DMA, the window rules in the PC host | An iris sequence in melonDS matches the PC host. Done: centre within a line; 196 PC tests |
| 8d | Tweens (Godot's API): owners and targets, pools, property / interval / callback / method steps, `Trans` and `Ease`, `parallel`, `setLoops`, `finished` | Tests on curve values, step order, a freed target, a freed owner. Done: 204 PC tests |
| 8e | Input actions (`ui_*`, `input.json`); `Control` (focus, touch) and `Button`; Catcher's title and credits scenes | Title -> game with an iris on Play, on DS and PC. Done: 218 PC tests |
| 9a | Save data: `DL_SAVE` struct, record format with CRC-32, version rules, tmp/rename/backup sequence, PC backend | Tests on round trips, changed structs, a power cut after every step, corrupt files; a PC save loads. Done: 227 PC tests |
| 9b | DS/DSi backend (`fatInitDefault`, `/data/NAME/`), no-storage path; Catcher's best score on its title | Best score survives a restart on PC, melonDS and a DSi; runs without an SD card. Done in melonDS (DLDI) and PC; DSi hardware to check |
| 10a | On-screen keyboard: generated default, `Keyboard` node, Catcher's name entry | Typing by tap and d-pad on DS and PC. Done: 236 PC tests |
| 11 | The console: `os::` clock and settings, lid (onPaused / onResumed, the engine sleeps), `debug::log` | Done: 242 PC tests; F3 lid in the PC host; log and firmware name in melonDS. Sleep on a DSi still to try |
| 12 | Physics bodies: sweep primitive, `PhysicsServer` queries, `StaticBody2D` / `CharacterBody2D` / `RayCast2D`, Bricks | Done: 257 PC tests; Bricks on PC and in melonDS |
| 13a | `zIndex` (relative), `ySortEnabled` / `ySortOrigin`, z to hardware priority | A sprite between two layers on DS and PC; sort tests. Done |
| 13b | `Camera2D` (Both / Top / Bottom, follow, limits, smoothing, margins, offset), `CanvasLayer`, `Parallax2D` | A scrolling test scene on both screens. Done: gallery `camera` scene; 270 PC tests |
| 13c | Tiled converter (maps to scenes), `TileMapLayer` drawing, flips, animated tiles, objects, tile queries; scene instances | A Tiled map larger than the screen, scrolled, on DS and PC. Done: layers, converter, scene instancing, objects, tile animations and custom data |
| 13d | Convex polygon sweeps (slopes, rotated rectangles), tile collision by grid walk, one-way, stop on slope | Hand-worked tests; walking slopes and one-way platforms. Done |
| 13e | A platformer (Tiled levels, CC0 tiles) | Played on DS and PC |
| 3a'' | Reference docs: `///` on every registered engine type and member, extracted into docs.json by dlscene | Done: 334 PC tests; a test fails on an undocumented engine member |
| 3c | The canvas: world view and screens view (the engine's renderer), select, move, rotate, scale, snapping, nudging; a game's art, fonts and maps loaded at run time; edits inside instances as overrides | Done: 332 PC tests; a coin moved on the canvas shows in the game |
| 3b | The editor program: window, docking, project and scene open / save (unchanged scenes untouched), undo, command palette, focus | Done: 319 PC tests; saving the platformer unchanged leaves it byte for byte |
| 3a | Engine work for the editor: Marker2D, point-list properties (polygons in scene files), canonical scene files with comments (`dlscene --format`), `project.json`, runtime textures, the converter's and tree's editor mode | Done: 314 PC tests; examples moved to `project.json` |
| 3a' | The PC host's resource monitor (F4): Dear ImGui and IBM Plex vendored, frame-stage timing, OAM owner records, a PC-side effect log | F4 in the platformer shows every counter with highest values. Done: 301 PC tests; nothing added to the DS build but the frame-stage times |
| 10b | Custom keyboard art (Aseprite tags and slices), PC keyboard typing | A custom keyboard from a test `.aseprite`; tests on the rules |
| 3 | Editor (after phase 4, decided 2026-11-23: a real game first shows what the editor must support) | Visual node placement and editing; both Play buttons work |
| later | Code hot reload (game code as a shared library in the PC host), `Camera2D`, tilemaps, 4bpp, scene instancing, handles | As needed |

### Feature catalogue: what the DS and DSi offer (2026-11-25)

Taken from the BlocksDS tutorials (basic, intermediate, advanced:
https://blocksds.skylyrac.net/tutorial/), to see what duality exposes and what it could. Target:
the DSi (its own SD slot, 16 MB RAM); DS-only hardware (the GBA slot) is left out. Each "next" or
"later" row still needs its own design discussion.

| Area | Feature (BlocksDS API) | In duality | Recommendation |
|---|---|---|---|
| Input | Buttons, touch (`scanKeys`, `touchRead`) | Done: `input::`, actions, `Control` | — |
| Input | Lid (`KEY_LID`; libnds sleeps a few frames after closing) | 11: `onPaused` / `onResumed`, `input::lidClosed` | Built: the engine sleeps between frames (`os::setSleepOnLid`) |
| Input | Microphone (`soundMicRecord`; 12-bit DS, 16-bit DSi) | Built 2026-11-29 (phase 18): `input::micLevel`, the `Mic` button in actions, `audio::` recordings | Pitch detection; 12-bit samples |
| Input | DSi power button (libnds' ARM7 `i2cIRQHandler`; default: reset at once, off when held) | C2: every node's `onPowerButton()`, in DSi builds | Built 2026-12-22 ("The DSi's power button"); the time the console allows still to measure on a DSi |
| Input | Software keyboard (`keyboardDemoInit`, BG3 of the sub screen) | 10a: `Keyboard` | **Built (10a; 10b: custom art): our own `Keyboard` node**, [docs/learning/keyboard.html](learning/keyboard.html): one background image (keys on the tile grid; pages as maps; highlight as a palette swap), a default generated at run time, custom art as Aseprite with a slice per key. Same cost as libnds's, PC host too, a `Control` |
| System | Clock (`time()`, `localtime`; RTC on the ARM7) | 11: `os::now()` | Built |
| System | Firmware settings (`readUserSettings`: name, birthday, language, favourite colour) | 11: `os::userName()` etc. | Built (Catcher's default name) |
| System | Battery level (`getBatteryLevel`; DSi 15 levels), backlight (`systemSetBacklightLevel`) | Built 2026-11-29 (phase 18): `os::battery`, `os::setBacklight` | A battery icon node, if a game wants one |
| System | DSi's 16 MB RAM and 134 MHz CPU (`isDSiMode`, `setCpuClock`, `*.twl*` sections) | Built 2026-11-28: project.json `"console": "DSi"`, `os::isDSi()` (phase 15) | Larger default pools for DSi games, if games want them |
| Video 2D | Sprites (4/8bpp, affine, double size, extended palettes) | Done | — |
| Video 2D | Tiled and image backgrounds, extended palettes | Done (BG1 text, BG2/3 images) | — |
| Video 2D | Affine backgrounds: rotate / scale a layer (`bgRotate`, `bgSetScale`) | Built 2026-11-28: display mode 5, the image layers are extended rotation layers; Background2D / TileMapLayer turn and scale with their node | Per-line: line programs (docs/learning/compositor.html) |
| Video 2D | Large maps: scrolling past 512x512 by streaming the map | Built 2026-12-19 | F8a: the hardware map as a ring; F8b: layers past 64 cells read from the card in 2 KB chunks ("Phase 13") |
| Video 2D | Brightness, colour effects, windows, mosaic, HBlank DMA | Done (phase 8); windows and per-line registers for games 2026-11-28 (the compositor) | — |
| Video 2D | Alpha blending of sprites and layers (`BLDALPHA`, `SpriteMode_Blended`) | Built 2026-11-28: `modulate`'s alpha (Node2D, inherited; it replaced `opacity`) on Sprite2D, Background2D, TileMapLayer; its colour tints through palette copies | One level per screen (the frontmost's); layers opaque while a dim is on; Labels not translucent (docs/learning/transitions.html, section 6) |
| Video 2D | Object window (sprite-shaped window: spotlights, masks) | Built 2026-11-28: `Sprite2D.asWindow`, `ScreenWindow` shape Sprites | — |
| Video 3D | The 3D engine (main screen; 2048 triangles / frame; lights, fog, toon, outlines) | No | Later, its own phase: e.g. a 3D layer behind 2D, or GL2D for more than 128 sprites |
| Video 3D | Video capture, render to texture, motion blur, dual-screen 3D at 30 fps | The echo (motion blur, 2D) built 2026-11-28: `ScreenEnvironment.echo` (bank A lent, main sprites in bank E) | One picture across both screens, render to texture: not built (no free bank the sub engine can read) |
| Sound | Maxmod: modules, effects, jingles | Done (phase 7) | — |
| Sound | PSG square and noise channels (`soundPlayPSG`) | Built 2026-11-29 (phase 17): chip sounds, `sounds/NAME.sfx.json`, on channels 8-9 and 14-15 | Chip instruments in sequenced music (Furnace) |
| Sound | Streamed audio (Maxmod streams) | No | Later: long recordings, voice |
| Storage | SD card files (`fatInitDefault`, `sd:/`, `fat:/`) | 9a PC; 9b DS | Phase 9 |
| Storage | NitroFS: files inside the ROM, loaded on demand (`nitroFSInit`, `nitro:/`) | Built 2026-11-28 (phase 16): `build/nitrofs/` packed into the ROM, `platform::openRomFile`; streamed music uses it | Art, effects and modules loaded per scene from it; a file API for games |
| Network | Local wireless, DS to DS, up to 16 players (DSWiFi) | No | Later, its own phase (a big design: lockstep or host-authoritative) |
| Network | Internet Wi-Fi (DSi: WPA2), TLS (Mbed TLS, libcurl) | No | Not planned (leaderboards at most) |
| Camera | DSi cameras (`cameraInit`, 640x480, YUV) | No | Later, DSi only (TODO below) |
| Speed | ITCM / DTCM placement, ARM instead of Thumb for hot code (`ITCM_FUNC`, `ARM_CODE`), `cpuStartTiming` | Built 2026-11-29: `DL_HOT` (core/math/scalar/intrinsics.h) puts the line tables' loops, the built-in line effects and the music decoder in ITCM as ARM code; `DL_ARM_FILE` (2026-12-06) compiles a whole file as ARM in main RAM (the 3D collision casts, 1.5x faster than Thumb) | Label drawing's loops, if profiling asks |
| Debug | `fprintf(stderr)` to melonDS / no$gba (`consoleDebugInit`) | 11: `debug::log` | Built |

### TODO: not yet designed

- **Furnace music (deferred 2026-11-29).** Furnace (the chip tracker) models the DS: 16 sample
  channels, the last 8 switchable to PSG (6 pulse with duty, 2 noise), duty effect `12xy`, 8-/16-bit
  and IMA-ADPCM samples; its `.fur` format is documented (`papers/format.md` in its repository);
  VGM has no DS chip, and its "command stream" export leaves instrument macros to the player. Plan if
  taken up: F1 a build-time `.fur` reader (DS system only) into a compact song; F2 an ARM9 sequencer
  (rows, ticks, instruments with volume / arpeggio / duty / pitch macros) on the PSG and sample
  channels through `audio::playMusic`, reusing chip sounds' stepping; F3 the common effects, with
  warnings for the rest; F4 a check against Furnace's own WAV export. Open: effects taking a song's
  channel while they play (NES-style, recommended) vs channels reserved for effects. XM through Maxmod
  covers music meanwhile (chip timbres as tiny looped square samples).

- **A release that installs and builds less (open 2026-12-21).** A new user of the full zip waits for
  the toolchain's install (Linux, macOS) and for a first engine build, and needs a PC compiler even for
  a DS-only game. Two choices cause most of it, each open for the owner:
  - A. The converter links the game's scripts to learn its node types, so every ROM build compiles it
    with a PC compiler. It could read the types from dlscript's scanner instead, which already reads
    every script header as text. The converter would then be one prebuilt program in the zip, and a
    ROM build would need only the bundled DS toolchain. Cost: the scanner can't evaluate a default such
    as `Vector2{3, 4} * 2`, so scripts would need defaults it can read, or the converter would stop
    relying on them.
  - B. Engine limits are `-DDL_...` flags that change engine classes' sizes, so a game with its own
    limits gets its own engine copy. The engine could read them at start-up and carve its pools from
    one block reserved at boot. Cost: no compile-time array sizes, and running out of DS memory shows
    at boot, not at link time.

  Three pieces for docs/toolchain-plan.md wait on A: a toolchain that works wherever it is unzipped
  (rewriting Wonderful's absolute paths to `$ORIGIN` / `@loader_path`, so no first-start install); a
  prebuilt DS engine in the full zip (with `engineDir` hashing the compiler's version, not its path; the
  converter's engine too, on every system if A is done, on Windows only if not); and a first-start dialog
  that uses an existing toolchain or SDL3 when one is found. Measured 2026-12-21 on Linux: the
  converter's engine objects are 17 MB, the PC engine's 256 MB (62 MB compressed), which stays a
  first-use build. Also: the editor refuses every Play without a DS toolchain, though Play on PC needs one
  only for a game with sounds (BlocksDS's mmutil makes the soundbank the PC host plays); since
  2026-12-21 the refusal opens a dialog as well as the Output panel's error.

Features we know we want but haven't designed or placed on the roadmap yet. Each needs a design
discussion before it's built.

- ~~Imported textures (Aseprite)~~: designed 2026-11-24, see "Phase 6" above.
- ~~Signals / event bus~~: designed 2026-11-24, see "Phase 4" above (step 4b).
- ~~Rotated collision shapes~~: built in 13d as convex polygons (Minkowski sums, not separating
  axes); measured in F7, see "Phase 13" above.
- ~~Physics bodies~~: built in phase 12 (see above); `RigidBody2D` not planned.
- ~~Text: a `Label` node~~: designed 2026-11-24, see "Phase 5" above. Still open: text in a
  sprite texture (world text), fonts from art files, multi-line text with wrapping, and how the
  text layer behaves once `Camera2D` exists (like Godot's `CanvasLayer`: it does not scroll).
- ~~Audio management~~: designed 2026-11-24, see "Phase 7" above.
- ~~Tweens~~: designed 2026-11-25, see "Phase 8" above (step 8d). Original note:
  Animating a property over N frames with an easing curve (Godot's `Tween`). Fits
  the fixed step (durations in frames, fixed-point easing). Open questions: how a tween refers
  to a property (likely through the registry's property reflection, 1d), storage (a pool), and
  what happens when its target node is freed.
- **Configuration warnings (noted 2026-11-25; built in step 3i, see the editor's steps).** Godot's `_get_configuration_warnings()`: a node
  type lists what's wrong with its setup, shown in the editor (and, until there is one, printed
  by dlscene when it converts a scene). First case: a `Keyboard` with no `label`, so the player
  can't see what they type. Others: a `Button` with no Label child, an `Area2D` with no shape.
- **The other inputs (noted 2026-11-25).** Buttons and the stylus are done (`core/input/`). Still
  to expose, through the same per-frame `input::` queries and the platform layer:
  - ~~Microphone~~: built in phase 18 (a level, the `Mic` button, recordings).
  - ~~Lid~~: built in phase 11 (see above).
  - Not inputs, but readable the same way: ~~the real-time clock~~ (phase 11), ~~the battery
    level~~ (phase 18). DSi only: the two cameras (a separate, larger design).
- **Scripting (measured 2026-11-24: Lua too slow for per-node logic).** A spike on the
  `spike/lua` branch (`spikes/lua/README.md`) ran Lua 5.5.1 in a DS build with one generic
  binding over the type registry, with no engine changes. Measured in melonDS for 64 nodes:
  - Godot-style Lua (`self.position = vec2(x, y)`): 8.5 ms per frame, peaks of 13.7 ms.
  - Lua with an allocation-free API: 3.9 ms.
  - Calling an empty script once per node: 0.7 ms (11 µs per call).
  - The same logic in C++: 44 µs.
  - ROM size: +190 KB.

  So Lua costs about 100 times more per node than C++. It is affordable for a few high-level
  scripts, not for game objects in bulk; it also conflicts with "no heap during gameplay" and
  fixed-point maths.

  **Nim works (spike 2026-11-24, branch `spike/nim`, `spikes/nim/README.md`).** All of Catcher
  is written in Nim, uses the same scene files, and runs in melonDS and the PC host.
  - Nim compiles to C++, so it runs at C++ speed. The ROM is 209 KB against 204 KB.
  - Bindings import the engine's types as they are: `Fx` is `fx12`, so results are bit for bit
    the same.
  - A `nodeType` macro emits each node's C++ class (`DL_NODE`, fields, `DL_TYPE`, forwarders to
    the Nim procs), so the registry and scene files see Nim types like C++ ones.
  - The engine needed no changes.

  Decided 2026-11-24: Nim stays on its branch for now; imported art comes first. Mainstream
  alternatives were considered:
  - Rust can't extend C++ classes and is not higher level.
  - Embedded Swift's ARM9 support is unproven.
  - Zig has no C++ interop.

  Nim fits because it compiles to C++.

  Open before adopting it:
  - stepping through `.nim` source in gdb;
  - Nim panics going to the crash screen;
  - games with several Nim modules;
  - checking types in the bindings, so mistakes don't surface as C++ errors in generated code;
  - keeping the bindings in step with the engine API.

  Separately, C++ code hot reload on the PC host would shorten iteration without changing the
  DS side.
- **Scene file watching: polling vs. OS notifications** (decided 2026-11-23: keep polling for now).
  The PC host checks scene files' time and size every 15 frames (`pc_tools/scene_files.cpp`);
  measured 0.38 ms per check of one file on Windows, about 0.15% of a core, growing with the
  number of files. Event-driven alternatives: per-OS APIs (`ReadDirectoryChangesW`, `inotify`,
  `FSEvents`) or a small library (dmon, efsw); they still need the same "wait until it settles"
  step, because editors save via a temporary file and a rename. Revisit if the cost becomes
  visible (many scene files), and once the editor exists it can tell the running game directly
  when it saves, leaving file watching only for hand edits.

## Decisions

| ID | Decision | Notes |
|---|---|---|
| D1 | Nodes in scene memory (bump allocator), pools for runtime spawns, plain pointers for now | Handles when needed |
| D2 | A palette per texture (Phase 6): 4bpp if ≤ 15 colours, else 8bpp with an extended palette | Slots per screen, reference-counted; the shared palette of procedural textures is extended palette 0. (Until 6a: one shared 256-colour palette) |
| D3 | Global transforms computed once after `process()` | Inside `process()` they are one frame old |
| D4 | Large images on tiled 8bpp layers BG2/BG3, distinct tiles stored once, the window on screen written by the renderer (6c) | Any size up to 1023 distinct tiles; clipped and scrolled; rebuilt only per 8 pixels of movement. One image per layer and screen |
| - | Build-time budgets (G2, 2026-12-11): the scene run adds up each scene file, instances included, and fails on 3D textures that don't fit its VRAM recipe; the model run fails a collision mesh too dense for one body (`mostTrianglesNearABody`, the import setting `collisionBody`); polygons and vertices past 90 % warn (Sprite3D, particles and 2D sprites drawn through 3D count a quad each), as do group memberships past 90 % of the game's `groupMemberships` limit. Limits are the game's own: dlscene is built with its `LIMIT_DEFINES`. Totals print with the build's report and show in the editor's asset inspector | The scene run reads the model run's `models.costs.json` (`asset_costs.h`) instead of encoding the models' textures again (23 s on the look test), so make runs it after the model run |
| - | Fixed step locked to VBlank, no `dt` | Accumulator catch-up possible later |
| - | Global input snapshot per frame | |
| - | Screen gap G = 64 px | Configurable |
| - | Engine owns the loop | `Game` is temporary until `SceneTree` |
| - | Godot naming: `Node`, `Node2D`, `Sprite2D`, `SceneTree`, `ready`, `process`, `queueFree` | |
| - | Scenes are runtime data (registry + scene memory), not generated C++ | Enables hot reload and loading levels from files |
| - | Game scripts are C++, one header per class; the build writes their `DL_TYPE` (dlscript) | Public fields are properties (Unity's rule). Nim is the fallback if C++ stays too heavy (2026-11-27) |
| - | Platform-neutral core; DS-shaped platform interface; the platform is chosen at link time | |
| - | Editor is bespoke (Dear ImGui + SDL3), not Godot | It links the real engine code |
| - | A scene per screen (2026-11-28): a scene file's `"layout"` is Dual (both screens) or Single (one, its own world); two `SceneTree`s in a `SceneStage`, one per 2D engine, sharing one block of scene memory from its two ends; moving or swapping flips the engines' screens (one register bit). `Engine` and `Screen` are separate types (Option A) | The alternative, one tree with a root per screen, would split physics, cameras, GUI and pools inside. Autoloads stay "later" for state that belongs to no screen |
| - | Groups (G5, 2026-12-11): a node's groups are `core::hashName` IDs in one fixed table of 128 {group, node} pairs shared by both trees, kept while the node exists (in the tree or not); queries scan the table and skip nodes outside the asking tree | 1 KB of RAM, no bytes on `Node` (the count shares padding with two bit-field flags). A scene file's `"groups"` key, version 9 of the binary; the editor's Groups tab (beside the Inspector) adds and removes them |
| - | Dialogue in ink (D0/D1, 2026-12-13): inkcpp vendored with fixed limits, stories compiled into the ROM's files by inklecate and dlstory | No format of our own. +118 KB of ARM9 code in a game that plays a story, nothing in one that doesn't; worst line 3.6 ms on the DSi |
