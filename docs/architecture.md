# Duality architecture

Duality is a small, DS-specific 2D engine with Godot's shape: a node tree, scenes, `ready()` / `process()`.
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

**Non-goals:** 3D, shaders, a scripting language, an asset import pipeline (assets are procedural),
being a generic cross-platform engine. The platform interface is shaped like the DS, not like a
generic graphics API.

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
      tree/                running the tree: SceneTree, ScenePool, the Renderer (draw pass:
                           nodes -> DisplayState), PhysicsServer (overlap pass, queries), GuiInput (focus and
                           taps), Tween, transitions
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
Renderer in nodes/tree/ reads the tree and hands render/ plain data: a Label passes a
`label_text::TextBox`). Within a layer, subfolders are roles, by the question a file answers:
in `nodes/`, what a node is (object/), running the tree (tree/), scene files (io/), and the node
types by domain (2d/, audio/, gui/). "Scene" means a scene file, as in Godot. General-purpose
maths goes in `core/math/`, never in the file that first needs it. Game code never includes
`platform/`. The PC host's tooling that reads the tree (resource monitor, scene-file reloading, F2
shapes) lives in `pc_tools/`, above the nodes; `platform/pc/` calls it through
`pc_tool_hooks.h`, which the PC `main.cpp` fills in. Engine macros use the `DL_` prefix.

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

`nodes/tree/renderer.cpp`, run every frame after the propagation pass. It contains no hardware calls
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
  newcomers 2026-11-28). Fonts: IBM Plex, compiled in with `#embed`.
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

## Phase 2 and 3: PC host and editor

> **Phase 2 design (agreed 2026-11-23; cross-platform: SDL3 via pkg-config, MSYS2 GCC 16 on Windows):** [pc-host.html](learning/pc-host.html): platform/pc with SDL3,
> software imitation of the sprite engine (interactive), input mapping, scene hot reload, build
> targets, what the host does not imitate, and decisions. Note: our MinGW GCC has no
> AddressSanitizer (no libasan); UBSan in trap mode works and is on in every PC build and the tests.
> Debugging: `.vscode/` (launch, tasks, IntelliSense configurations "PC" and "DS"); F5 builds
> `build/pc-debug/` (-O0) and runs it under gdb, stopping in `core::panic` and on crashes/UBSan traps.
> PC object files depend on `build/pc*/flags.txt`, so changing flags rebuilds.

- **PC host:** `platform/pc` in an SDL3 window. It draws the `DisplayState` by imitating the
  sprite hardware in software and enforces the same limits. Provides AddressSanitizer/UBSan,
  a debugger, unit tests, and data hot reload (edit a scene, the running game reloads it).
  Later: game code as a DLL, reloaded after an incremental build, with a scene restart.
- **Editor plan (agreed in outline 2026-11-26):** [editor-plan.md](editor-plan.md): identity,
  focus rules, the full feature list (v1 / later), engine work first (Marker2D, polygons in
  scene files, inspector hints, docs extraction, project file, canonical JSON), the program's
  architecture and toolkit (SDL3 + Dear ImGui + SDL_Renderer, SDL processes and pipes), sub-phases
  3a-3i. Visual identity: [editor-identity.html](editor-identity.html). Step 3a' (the resource
  monitor, Dear ImGui vendored) is done: see "Debug tools" above.
- **The editor's known limitations (kept current; remove an entry when it is fixed):**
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
- **Step 3j: the scripting reference (plan 2026-11-29).** The Docs panel showed only registered
  members (the `DL_TYPE` lists): `Node` had no methods, and `input::`, `os::`, `Tween`,
  `SceneTree`, save data and `fx12` were absent, so a newcomer couldn't find the code API.
  - *Decisions:*
    - **D0, the reader is libclang** (MSYS2 `mingw-w64-ucrt-x86_64-clang`; a spike: 0 errors on
      108 headers, exact signatures, ~1 s per run, 196 MB of DLLs). The line scanner it replaces
      couldn't see access, namespaces or multi-line declarations. It runs in **`dldoc`** (built
      once in `duality/build/tools/`, like dlproject), never in dlscene or the static test
      program: `docs.json` is the editor's, so a ROM build doesn't need LLVM. The `DL_TYPE` text
      search stays (it reads our own macro syntax). Without libclang a build skips the docs.
    - **D1, `///` is the opt-in**: a public declaration with a `///` block is user-facing API;
      `//` stays internal. Most public declarations (1823 in the spike) are engine-internal.
    - **D2, `/// @page Name`** in a header's first block makes the file a reference page; every
      documented public declaration in it belongs to the page (namespaces and plain classes alike).
    - **D3, members carry their signature** as declared (libclang's printer, no body). A
      registered type's documented public members beyond its registrations are its "code"
      members; the panel marks them apart from the registered ones.
    - **D4, the panel** (step 2): a "Scripting" list of pages under the type tree; code members
      on a type's page; virtual members of `Node` under "Override".
    - **D5, coverage**: registered members stay a failing test; code docs are opt-in, so the
      test checks only a short list (`Node`'s life cycle, `getNode`, `queueFree`,
      `createTween`, `moveAndSlide`) and that every page documents something.
  - *Steps:* 1 `dldoc` (reader, pages, code members, `docs.json`; dlscene stops writing docs);
    2 the catalog and the panel; 3 `///` on the node classes' user API; 4 the pages
    (`SceneTree`, `Tween`, `input`, `os`, `debug`, save, `fx12` / `Vector2`).
  - *Status:* step 1 done (2026-11-29). `tools/dldoc` (`declaration_reader`: libclang;
    `main`); `duality/asset_pipeline/source_code/doc_extractor` takes its `DeclarationDoc`s and adds `code` per
    type and `pages` to docs.json; duality.mk runs dldoc only when a header or source
    changes (also for `build registry`); dlscene no longer writes docs. Output identical to
    the old scanner's for every registered member. Tests: the join, pages and doc text in
    the static program; the reader and the engine's completeness in
    `build/tests/dldoc_tests.exe`. The editor without a docs.json shows the engine's types
    without text until its registry build ends. Nothing has `@page` or code docs yet (steps
    3, 4).
    Step 2 done (2026-11-29): the `TypeCatalog` reads `code` per type (`CatalogCode`), the
    registered members' signatures and `pages` (`CatalogPage`, sorted; `findPage`). The
    Docs panel: a "Scripting" list of pages under the type tree ("(no pages yet)" until
    step 4); a page shows its file, doc, then Types, Functions, Variables and constants,
    each declaration as written with its doc below; a type's page ends with "Override" (its
    virtual code members) and "Code" (the others); a registered member's signature is its
    name's tooltip. The filter also matches code members' and page entries' names
    (`getNode` finds Node). Tests: `tests/editor/project/test_type_catalog.cpp`.
    Steps 3 and 4 done (2026-11-29), comments only. Code members: Node (life cycle, lookup,
    tree, `queueFree`, `createTween`, `is` / `as`), Node2D, AnimatedSprite2D, Camera2D, Label,
    TileMapLayer, CollisionObject2D, PhysicsBody2D, CharacterBody2D (`moveAndSlide` and the
    floor / wall queries), RayCast2D, the line effects' overrides, Control (focus), Button,
    Range, BoxContainer, AudioStreamPlayer. A registered accessor's setter stays `//` (a
    `///` would list the property twice). Pages: SceneTree, Tween, Input, OS, Debug, Save
    data, fx12, Vector2, Signals. The D5 test (`the_engine_documents_its_core_code_api`)
    checks Node's list, `moveAndSlide` and that every page has text and entries.
    Then (2026-11-29): friend functions are read (fx12's and Vector2's operators, `abs`);
    a line indented four spaces past the usual one (`///     code`) is an example, kept
    line by line and drawn as a code block (a framed box, unwrapped); an abbreviation's dot ("e.g.")
    doesn't end the summary; an accessor's property carries its `setter` (docs.json), shown
    as "set with setText()" under it, and a setter never becomes a code member.
    Then the last gaps: an enum entry lists its values (the reader keeps every enum
    constant, documented or not); on a page, a documented alias of a class template
    (`using fx12 = Fixed<12>`) renames `Fixed<Frac>` and `Fixed::` in its entries; a
    node header's documented declarations outside any registered class (a result struct
    such as KinematicCollision2D, ScreenLine) are code of the first type declared there.
    The panel draws a class entry's members under it, indented.
- **The smaller v1 features, part 1: files (2026-11-28):**
  - **Outside changes** (`editor/project/game_folder/project_watcher`, tested): once a second the editor compares
    the times of `scenes/`, `art/`, `maps/`, `fonts/`, `sounds/` and `project.json`. A changed scene
    reloads in its tab if it has no unsaved changes (its own saves are recognised by their text),
    and the preview is built again (an instanced scene may have changed); changed assets are
    converted again; project.json is read again.
  - **File operations** in the FileSystem panel: New folder (menu; right-click the empty space for
    the project folder), Rename (F2), Delete (Del; to the Recycle Bin on Windows,
    `editor/project/game_folder/recycle_bin`), and drag a row onto a folder row (or the empty space) to move it.
    A rename or move updates the scene files that name the assets it renames, as Godot does
    (`editor/project/game_folder/file_operations`, tested): Texture, Sound, Font, Scene and TileMap properties
    in props and overrides, and instances. Game code is not edited; Output lists the source files
    that quote an old name. **P4 (2026-12-12, docs/editor-plan.md section 11):** open scenes take the
    rename in memory as an undoable edit (`SetSceneFileCommand`; their files are left alone), and an
    open scene's own file can be renamed: its tab follows (`SceneDocument::fileMoved`, the watcher told
    with `markSeen`). project.json's `startScene` / `startSceneOther`, materials' `albedoTexture` and
    effects' `texture` follow, rewritten value by value so comments stay. Materials are a file kind
    (`materialOverride` follows). A model's rename reaches its instances and its `NAME/...` meshes,
    materials and images (Mesh, Material, Texture, CollisionMesh properties). An `.import.json` and a
    model's `materials/NAME/` folder move with their file. A move that would leave an asset without a
    name (art out of art/, a scene into a subfolder of scenes/, a new extension) is refused. The
    watcher also watches models/ and materials/. Checked on a copy of the wizard: its sky model, its
    particle texture and its start scene renamed, the game built and three replay frames came out
    byte-identical.
- **The smaller v1 features, part 5: canvas (2026-11-28):**
  - **Rulers** along the canvas's top and left edges, in world pixels (labelled ticks a power of
    two apart), the cursor marked. **Click-cycling:** Alt+click selects the next thing under the
    cursor, front to back, so a covered node can be picked (`CanvasItems::pickAll`).
  - **Gizmos:** a Control's box (`gizmos/control_gizmo`; Button and game GUI types), drawn so it
    can be seen and clicked, with eight handles that resize it about its centre; Camera2D limit
    handles, one per set limit; a Parallax2D marker with its scroll scale. Label has no size
    (one line, as wide as its text) and AudioStreamPlayer no place in the world, so neither has
    a gizmo.
  - **View > Editor and code side by side** (`editor/app/side_by_side`): the editor takes the
    left 55 % of its screen's work area, VS Code the rest (the window whose title names the
    project's folder; Windows API, elsewhere only the editor moves).
- **The smaller v1 features, part 4: multi-select (2026-11-28):** a document has a main
  selected node (the inspector's, the gizmos') and `alsoSelected` (its own nodes). The tree:
  Ctrl+click in or out, Shift+click a range. The canvas: Shift+click in or out, a box dragged on
  empty space (Shift: adds). Moving (the drag, the arrows), Delete, Duplicate, Copy / Cut and a
  property set in the inspector go to every selected node, as one step of undo (`CommandGroup`);
  a node inside another selected one counts once (`scene_paths::outermost`). Tested.
- **The smaller v1 features, part 3: types (2026-11-28):**
  - **Change type...** (the Scene menu, the tree's menu) picks a node's new type in the Add node
    dialog; its property values stay (ones the new type lacks are listed under "Not in the type").
    Not for instances.
  - **A script on an instance**: an instance may have a `"type"` derived from its scene root's
    (docs/learning/scenes.html, section 8; the converter checks the derivation, tested). Attach script
    works on instances and derives from the root's type; **Detach script** removes it (an
    instance) or gives the node its script's base type.
- **The smaller v1 features, part 2: nodes (2026-11-28):**
  - **Copy, Cut, Paste** (Ctrl+C / X / V, the Scene menu and the tree's menu;
    `editor/document/tree_edits/node_clipboard`, tested): the node and its descendants go to the system
    clipboard as JSON, with the connections inside the branch (both ends), so they paste into
    another scene too. Paste puts them under the selected node, named uniquely.
  - **Save branch as scene** and **Make local** (`editor/document/tree_edits/branch_scene`, tested), as
    Godot's. Save branch writes `scenes/NAME.scene.json` from the node and its descendants (with
    their inner connections) and makes the node an instance of it; connections from the rest of
    the scene to the node itself stay, ones to nodes inside it are dropped (Output counts them).
    Make local turns an instance into its scene's nodes: the instance's name, place and props over
    the root's, each inner node's overrides, the scene's connections. Both undo (the new scene
    file stays).
- **Step 3i: built-in docs and configuration warnings (2026-11-28):** section 5.12 and section 4,
  item 6 of the plan.
  - **Docs panel** (Help > Docs, or **F1** at the selected node's type; `editor/panels/docs_panel`):
    every type, the engine's and the game's (#), as a tree by base class with a filter; a type's
    page has its summary and details, links to its bases and the types built on it, a button to
    the walkthrough page about it (`docs/*.html` in the browser; a type without one uses its
    nearest base's), and its properties (type, default, doc), signals and methods. The text is
    the `///` docs from `docs.json`, the same as the tooltips.
  - **Configuration warnings** (`duality/asset_pipeline/scenes/configuration_warnings`, tested): a table of rules
    over a node's data, not code in the node classes, so the DS pays nothing. No texture
    (Sprite2D, Background2D), no map (TileMapLayer), no stream (AudioStreamPlayer), no label
    (Keyboard), no Label child (Button), a polygon of fewer than 3 points, a RayCast2D aimed at
    (0, 0). The editor works them out for the active scene when it or the types change
    (`editor/project/node_types/scene_warnings`) and shows them as a yellow mark on the tree row (its
    tooltip lists them), at the top of the inspector, and in Problems.
- **Step 3f, part 3: the Signals panel (2026-11-28):** section 5.7 of the plan, a tab beside the
  Inspector as Godot's Node dock (`editor/panels/scene/signals_panel`). For the selected node: each
  signal of its type and bases, with its arguments, and under it its connections in this scene
  (target and method; **x** disconnects, **code** opens the target class's file); then
  **Incoming**, the connections that call its methods. **Connect** opens a dialog: the target
  node (any node of the scene, indented as the tree; the root by default), then a method of the
  target's type whose arguments are exactly the signal's (as the converter requires), or a new
  name (`on` + the signal by default), with a stub to copy and a button to open the class's
  file. Connect and Disconnect are scene commands (`editor/document/value_edits/connect_signal_command`,
  `disconnect_signal_command`), so they undo; the model is `editor/project/node_types/signal_connections`
  (tested). An instance's type is its scene root's, as for the inspector.
- **Step 3h, part 2: Problems, debug options, export (2026-11-28):**
  - **Problems** (`editor/panels/output/problems_panel`, a tab beside Output; the parser
    `editor/project/builds/build_problems`, tested): the errors and warnings of Play's last build and of
    the last types update, each replacing its own list. GCC's `file:line:col: error:` and the
    converters' `file: error:`; notes and make's own lines left out; repeats kept once. A click
    opens the file at the line in the code editor (a scene in its tab). A failed Play build
    brings the tab to the front.
  - **Debug options** for Play on the PC host, in the target dropdown: collision shapes, start
    paused, the resource monitor open, muted, window scale. They are the PC host's new arguments
    (`--shapes`, `--paused`, `--monitor`, `--mute`, `--scale N`; `platform/pc/host_options.h`). The PC host gained **pause and step**:
    F6 pauses or resumes (the last frame stays, with a banner; the sound pauses), F7 runs one
    frame. The engine runs a fixed step, so a step is exact.
  - **Export** (Project > Export ROM): the DS build of the start scene, then `NAME.nds` copied
    into a folder the OS's dialog picks; Output says where and how large.
- **Step 3h, part 1: Play (2026-11-28):** three buttons in the middle of the menu bar, as Godot's:
  **Play** (F5, the start scene), **Play this scene** (F6, the active tab's) and **Stop** (F8), and
  the target beside them: the **PC host** or **melonDS** (remembered per user, with the
  emulator's path; default `melonDS.exe` beside the duality folder, as `tools/run.cmd`).
  Play saves the open scenes (the build reads the files), then `editor/project/builds/game_runner` builds
  in the background (`build pc`, or `build START_SCENE=...` for the DS) and runs the game beside
  the editor (`build/pc/NAME.exe --scene ...`, or melonDS on `NAME.nds`). The build's lines and
  then the game's (the PC host's `debug::log` goes to stderr, unbuffered; melonDS's log includes
  the ROM's) stream into Output as they come, errors red, warnings yellow. Play while a game runs
  stops it first (the PC host's exe can't be rebuilt while running). One build at a time in a
  game folder: Play waits for a types update that is running, and the types update waits for
  Play's build.
- **Step 3g, part 3b: Project Settings (2026-11-28):** Project > Project settings, as Godot's
  (`editor/panels/project_settings_window`), three tabs: **General** (project.json: name, title,
  subtitle, author, start scene from the scenes and maps, icon), **Collision layers** (names of
  bits 1 to 32, value shown), **Input map** (input.json: each action with a toggle per DS button;
  add, rename, remove; the built-in `ui_*` actions listed with their default buttons, rebound by
  toggling, Reset back to the default, which removes the entry). Saved as edited, as Godot does
  (a field when left, a button at once); a value the build would refuse isn't saved, its problem
  shown. The files are data in `duality/asset_pipeline/`: `project_file` gained `checkProjectFile` and
  `writeProjectFile`, and the new `input_map_file` reads and writes input.json for both the
  editor and the build's converter (`input_converter` now uses it; tested, including that the
  built-in actions match the engine's). Comments before a file's opening brace are kept.
- **Editor Settings (2026-12-06):** Edit > Editor settings (`editor/app/editor_settings_window`),
  beside Project Settings and split from it by where a value belongs: project.json goes into the
  game's repository, so it holds what the game is; paths depend on the machine, so they go in the
  per-user settings.json. One tab, **Paths**: the code editor's command, and the **emulators**: a
  list the user names, adds to and removes from, each a program and its arguments (`{rom}` for
  the ROM's path, the default), plain C++ in `editor/project/builds/emulator_command` (tested).
  Play's targets are PC host, each emulator by name, DSi; the choice is kept by name and falls
  back to the first emulator when that one is gone. Settings without a list start with melonDS and
  DeSmuME at their places beside the duality folder (or the single paths set before the list).
  It replaced the separate code editor popup and the Play menu's emulator picker. The toolchain's
  folders join this tab when the build stops assuming `C:\msys64` (docs/toolchain-plan.md, which planned a separate Edit > Toolchain).
- **Step 3g, part 3a: files dropped from the file manager (2026-11-27):** drag files or folders
  from Explorer onto the editor and they are copied where the build reads them
  (`editor/project/game_folder/file_import`, tested): art to `art/`, effects to `sounds/`, modules to
  `sounds/music/`, maps and tile sets to `maps/`, fonts to `fonts/`, scenes to `scenes/`,
  sources to `source/`; dropped on a FileSystem folder row, into that folder if it is under the
  kind's home (outlined in cyan while dragged over; SDL's `SDL_EVENT_DROP_POSITION`, since no
  mouse moves arrive during an OS drag). Names are made safe for the build (lower case, `_`; a
  map or scene name can't start with a digit). Nothing is overwritten: a different file of that
  name gets `_2`, the same file is skipped. A map brings its tile sets and their images, a tile
  set its image, a font its `.bdf`. Formats the build can't read (`.tmx`, `.mp3`, `.jpg`) are
  refused with what to do instead. Afterwards the assets reload, and the first file is selected
  and shown in the inspector. Decision: copy, never move, and sanitise names on the way in
  (Godot keeps names; ours become build names, and Windows ignores case).
- **Step 3g, part 2: a file in the inspector (2026-11-27):** as Godot shows a resource. A click on
  a file in the FileSystem panel shows it in the Inspector until a node is selected again
  (`SceneDocument::selections` counts every select(), so a click on the node already selected
  counts too). `editor/panels/assets/asset_inspector`:
  - **Previews:** art at a whole-pixel zoom with its animation playing (a choice of animation,
    each frame for its own time); a map's tile layers fitted to the panel; a font's sample line;
    a sound effect's **Play** button, playing it as the build converts it (mono, at most 22050 Hz:
    `editor/panels/assets/asset_audio`, SDL audio started on first use).
  - **DS costs** (`editor/project/game_folder/asset_report`, tested): a sprite's hardware size and the image's,
    colours and 4bpp / 8bpp, frames and animations, VRAM of a screen's 128 KB (all frames are in
    VRAM); a background's distinct tiles of a screen's 1024; an effect's length, rate and ROM; a
    module's size. **Warnings**: 8bpp (16+ colours: twice the VRAM), mostly padding,
    half-transparent pixels, a background near the tile limit, a long effect.
  - **Converter messages** for the file (ProjectAssets keeps the art converter's, by path), errors
    in red; buttons to open it (scene, code editor, its program) and show it in its folder.
  - Fixed on the way: ImGui's SDL backend samples every image smoothly unless told otherwise, so
    zoomed pixel art blurred (the canvas too); `editor/widgets/pixel_sampling.h` asks for nearest
    sampling around the game's pixels.
  - Done-check: in the editor on the gallery, robot_anim.aseprite showed Idle playing, "32 x 32
    sprite", "7, 4bpp", "31; animations: Idle (2), Walk (10), Jump (19)", "15.5 KB (31 frames of
    512 B), 12.1 % of a screen's 128 KB". The owner checked the sharp preview, the canvas and a
    sound.
- **Step 3g, part 1: the FileSystem panel (2026-11-27):** section 5.8 of the plan.
  - Replaces the Scenes list: the game folder as a tree, as Godot's FileSystem dock
    (`editor/panels/assets/file_system_panel`; the model `editor/project/game_folder/project_files`, tested): folders
    first, an icon per kind of file (`editor/icons/files/`), folded at first, a filter. build/,
    dot files, ROMs and saves are left out. Read again every 2 s, so files changed outside show up.
  - Double-click or Enter: a scene opens in a tab, a source or text file in the code editor, other
    files in the system's program for them (`SDL_OpenURL`); the menu also shows a file in the
    file manager and copies its path or its name in scenes ("characters/robot").
  - **Drag and drop** (`editor/widgets/asset_drag.h`: the payload is the asset's name): a texture
    onto the canvas makes a Sprite2D there, a scene or a map an instance (under the selected node,
    at the drop in its space, whole pixels); onto a scene tree row, the same as its child; onto an
    inspector field of its kind (Texture, Scene, Sound, Font), it sets it. New nodes are named
    after the asset (`assetNodeName`: "characters/robot" -> "Robot").
  - The scene tree's rows became a shared `TreeRow` (`editor/widgets/tree_row`), so both trees
    look and behave the same. The default layout has a version (`EditorApp::LAYOUT_VERSION`): a
    saved layout of an older one is rebuilt once.
  - Done-check, in the editor on the gallery: unfolded art/characters, dragged robot.aseprite onto
    the canvas (a Sprite2D "Robot2" with its texture, where it was dropped), master.aseprite onto
    its Texture field (changed), bot.aseprite onto the tree row Base (a child "Bot"), and a
    double-click on scenes/camera.scene.json opened it.
- **Scripts in one header (2026-11-27):** "Type registry and properties", "Scripts". Attach
  script writes `source/NAME.h` only (the class, `ready()` and `process()` inside it, no
  `DL_TYPE`) and opens it at `ready()`; any game type declared in a header can be a base. The
  platformer's `source/platformer.cpp` and `hud.cpp` became `walker.h`, `coin.h`, `world.h`,
  `hud.h` (and `colours.h`, the palette). Done-check in the editor: Attach script on the Label
  `Hint` wrote `source/hint.h`; adding `int brightness` and `float notAProperty` to it showed
  Brightness in the inspector after the registry build, and not the float.
  - Also: tooltips have their own, smaller padding (`style.TooltipPadding`, a local change to ImGui); the default
    UI scale is 125 %; TileMapLayer has its own icon; node names in the examples (and the
    Button's `Focus` child) start with a capital, as do the editor's new instances and scene
    roots (`level1` -> `Level1`); the doc extractor no longer takes `input::Button` (an enum)
    for the `Button` class's declaration, nor `DL_TYPE(` inside a string for a call.
- **Polish, round 2 (2026-11-27):** from the owner's review against Godot.
  - **Icons are files:** `editor/icons/` (`nodes/TYPE.png` in the family's colours, `ui/NAME.png`
    as tinted masks; its README), 16x16 PNG read at start-up
    (`editor/widgets/editor_icons`) and drawn at whole pixel multiples. A new icon needs no code.
  - **Window:** the logo as the window's icon (since 2026-11-28 drawn from its shape at any size;
    since 2026-12-02 as pixel art on a grid of up to 32 x 32 cells, matching the README banner's wordmark;
    no longer repeated in the menu bar under the title bar's, `editor/widgets/editor_logo`, and built into the exe as its Windows icon by
    `tools/logo_icon`; `SDL3.dll` is copied beside the exe, so a pinned shortcut starts it; a dark title bar,
    `editor/app/window_frame`, in the theme's colours on Windows 11); the window opens maximized;
    the project's title no longer cut off. **View > UI scale** (100-200 %, default 125 %, per user):
    sizes and fonts follow; the panel layout, kept in pixels, is rebuilt when the scale changes.
  - **Menus** have more room. Since 2026-12-09 every gap and padding the editor sets itself is in
    `editor/widgets/editor_metrics.h`, scaled with the UI on the 4 px grid (`tools/check_spacing.py`).
  - **Instances, Godot's way:** an instance is one row; **Editable children** (its menu) lists its
    insides and lets the canvas pick them, saved as `"editable": true` on the instance (the
    converter checks it is a bool; the game ignores it). Otherwise a click on the canvas selects
    the whole instance. Instances nested in an instance are always one node.
  - **Lock and group, Godot's way** (2026-11-29, `editor/document/scene_queries/canvas_flags`): **Lock** (Ctrl+L;
    Ctrl+Shift+L unlocks) keeps the canvas from picking, box-selecting, dragging or nudging a node and
    everything under it (a click passes through to what's behind); the tree and the Inspector still
    edit it. **Group** (Ctrl+G; Ctrl+Shift+G) makes a canvas click on anything under a node select it
    (the outermost group). Saved as `"locked": true` / `"grouped": true` on the node's first line (the
    converter checks they are bools; the game ignores them). Shown as icons on the tree's rows (a click
    clears it), in its menu, and as toggles on the canvas toolbar beside the tools.
  - **Move up / down** among siblings (Ctrl+Up / Ctrl+Down: a later sibling is drawn in front) and
    **Copy node path** (Ctrl+Shift+C: the path as scene files and `NodeRef` name it) in the tree's menu.
  - **Reparent to new node...** (the Add Node dialog picks its type): a new node where the first selected
    one was, the selected ones (outermost) moved under it. **Make scene root**: the node becomes the root,
    the old root its last child with the rest of the tree. Paths and connections follow; `NodeRef`
    property values don't yet (as with any move).
  - **Inspector:** names in words with capitals (`runSpeed` -> "Run Speed",
    `editor/project/node_types/property_label`), cut with "..." when the column is narrow; the tooltip as
    Godot's: "Property runSpeed: fx12 = 2", then the summary only. A doc tag `@showIf PROPERTY
    VALUE ...` shows a property only for some values of another: a shape lists only its kind's
    fields (radius for Circle and Capsule, halfSize for Rect, height for Capsule, polygon for
    Polygon).
  - **Canvas:** the Screens view zooms (the wheel, whole steps, toward the mouse), pans (middle
    button) and fits again (F). The Text tab is **Source**: the file with line numbers and colours
    (`editor/canvas/source_tab/json_tokens`, `source_view`), and a Copy button.
  - **Dialogs:** Up / Down in a list dialog no longer move ImGui's focus too
    (`editor/widgets/list_keys.h`); dialog widths follow the UI scale. **Quick open** (Ctrl+Shift+O):
    scenes and source files by name; a scene opens here, a source file in the code editor.
- **Polish: the scene tree (2026-11-27):** rows drawn by the panel rather than ImGui's tree
  nodes: indent guides, a pixel fold arrow, the type's pixel icon from the identity
  (`editor/panels/node_icons`, family colours, drawn at whole pixel multiples), the name, and
  buttons at the row's end (open the instanced scene, open the script, show / hide). The type
  moved to the row's tooltip. A toolbar above: add a child, instance a scene, a filter (name or
  type; a row shows if it or one below matches), attach a script. A selected row keeps its
  colour under the mouse; the row's own buttons don't select it.
  - Also: deleting a game source file now relinks the game and the converter
    (`build/game_sources.list`, rewritten only when the set of files changes); before, a deleted
    class stayed in the registry and the ROM.
- **Step 3f, part 2: scripts and the code editor (done 2026-11-27):** sections 5.4 and 5.10 of
  the plan.
  - **Where a class is:** the doc extractor records each class's declaration (file and line) and
    docs.json carries them (`"file"`, `"line"`); the type catalog reads them. A game's path is
    relative to its folder (`source/platformer.cpp`), the engine's as the build gave it.
  - **Open script** (Scene menu, the tree's menu, a button beside a game type in the inspector):
    the selection's game type, at its class, in the code editor.
  - **Attach script** (same menus): a dialog asks for the class (default: the node's name in
    PascalCase), the base (default: the node's type) and the folder (default `source`, which
    must be it or inside it), and says why it can't when it can't (a taken or invalid name, an
    abstract base, a base declared in a `.cpp`, files that exist). It writes `NAME.h` and
    `NAME.cpp` (snake_case: `HudHint` -> `hud_hint`) from a template with `ready()`,
    `process()` and `DL_TYPE` (`editor/project/node_types/script_template`, tested), sets the node's type
    (`SetNodeTypeCommand`, one undo step) and opens both files. The source watcher (part 1) sees
    the new files and builds the registry; meanwhile the type is known by name and base
    (`ProjectAssets::addPendingType`), so the canvas and inspector show the node as its base.
  - **The code editor** (`editor/app/code_editor`): a command with `{file}` and `{line}`, VS
    Code's by default (`code -r -g {file}:{line}`), set in Edit > Editor settings (Paths) and kept
    in the user's settings. On Windows it runs through `cmd.exe /d /s /c "..."` (`code` is a
    batch file; the exact line is passed with SDL's CMDLINE property), with the file quoted. It
    runs on a thread; a failing command (not on PATH) is reported in Output.
  - `runProcess` (`editor/project/builds/run_process`) now runs both this and the registry build.
  - Fixed on the way: a command chosen in the palette runs on the next frame, so a dialog it
    opens no longer takes the same Enter as its own (the add-node dialog added its first type).
  - Done-check, in the editor on the platformer's world scene: Open script on `world` opened
    `source/platformer.cpp` at line 131 (`class World`); Attach script on the Label `hint`
    refused `Walker` ("there is a type called Walker in the game"), then wrote
    `source/hud_hint.h` and `.cpp`, opened them at the class and at `ready()`, showed `hint` as
    `HudHint #`, and the registry build compiled it ("Game types updated").
- **Step 3f, part 1: game types without a restart (done 2026-11-26):** section 5.11 of the plan.
  - `build registry` (duality.mk) rebuilds only the converter (the changed game files and a
    link; the engine's objects are shared) and runs it in a new registry-only mode
    (`dlscene --registry FILE --docs FILE ...`: no scenes read, so a scene that already uses the
    new property doesn't stop it). Measured on the platformer: about 3 s after a change to
    `platformer.cpp`, 1.7 s with nothing to compile.
  - `RegistryRefresh` (`editor/project/`) looks at `source/` twice a second; 0.3 s after a `.h`
    or `.cpp` changes, it runs `build registry` on a thread of its own (SDL_CreateProcess, the
    output read until the process ends, not until the pipe closes: a process the MSYS shell
    started can hold the pipe open). One build at a time; a save during a build starts another.
  - On success the app reloads only the types (`ProjectAssets::loadTypes`: registry.json and
    docs.json; art, fonts and maps stay) and rebuilds the preview; the inspector shows
    "Updating the game's types..." meanwhile. On failure the build's output goes to Output,
    errors in red.
  - Done-check: with the editor open on the platformer's walker scene, a field `airJumps`
    (`/// @range 0 3`) was added to Walker in `platformer.cpp` and saved; within seconds the
    inspector showed it as a slider under Walker #, it was set to 2 and saved, and the game
    built with it.
- **Step 3e: gizmos and collision shapes (done 2026-11-26):** `editor/canvas/view_2d/gizmos/`:
  - `Gizmo` (draw, hit test, bounds, handles, drag, finish / cancel, Ctrl+click and right-click
    edits), one per engine type that needs one, found by type name along the base chain
    (`GizmoSet`), so a game type uses its engine base's. Drawn in the world view only.
  - `CollisionShapeGizmo`: every collision shape drawn in the PC host's F2 green, faint unless
    selected or hovered; one-way and world-boundary arrows toward the open side. Handles:
    circle radius, rectangle edges and corner (stays centred), capsule radius and ends, polygon
    points (drag), edge middles (drag to add a point), Ctrl+click adds a point at the cursor,
    a right-click removes one (at least 3 stay). A polygon the engine would panic on (concave,
    a repeated point, a ninth point) is drawn red while dragging and refused on release, the
    reason in the canvas's status line. Geometry in `shape_geometry.h` (plain maths, tested).
  - Choosing Polygon in the inspector for a node with no points writes a 16 px square with it
    (one undo step): the engine refuses a Polygon with none.
  - `RayCastGizmo` (the ray, a handle on the tip), `CameraGizmo` (limits as a rectangle when
    set), `TileMapGizmo` (the selected layer's tile grid).
  - A click inside a shape selects a body that has no image; F frames it by its shape.
  - Done-check: on the platformer, a StaticBody2D added, given a Polygon shape in the inspector
    and dragged into a 48 px trapezoid under the walker's start, saved; in the PC host the
    walker lands and stays on it (F2 shows the same outline). A concave edit was refused.
- **Step 3d done-check (2026-11-26):** with real input only, on the platformer: a new scene
  (Ctrl+N, root Node2D), a Sprite2D (texture from the list, position typed), a Label (text, font
  from the list, position), an instanced coin moved to 64, 64; saved. The file was the expected
  canonical JSON, and the PC host ran it (`--scene NAME`).
- **Step 3d, part 3: instances in the tree (done 2026-11-26):**
  - Under an instance, its scene's nodes are listed greyed, folded at first, through nested
    instances (a map's coins and their sprites): `instance_insides.h`. Each row's path is the
    one `SceneDocument::selectedInner` uses, so a click selects what a click on the canvas
    would. These rows can't be renamed, moved or deleted: that belongs to their own scene.
  - A button at the end of an instance's row, and "Open NAME" in its menu, opens the instanced
    scene in a tab. A map's scene has no file to open; it comes from `maps/`, edited in Tiled.
  - A selection made on the canvas unfolds the rows above it and scrolls to it.
  - A NodePath inside an instance offers that instance's nodes, as paths from the node.
  - The insides are read again when this scene changes. An edit to the instanced scene in
    another tab shows once this scene changes or is reopened, the same rule as the preview.
- **Step 3d, part 2: the inspector (done 2026-11-26):** `editor/panels/scene/inspector_panel` and
  `property_editor`, driven by the `TypeCatalog`:
  - Properties grouped by the class that declares them, base first (Godot's order); the game's
    class marked #. A value shows what this file sets (bold, with x to remove it), else what the
    instanced scene sets (cyan; `node_values.h` resolves nested instances and their overrides),
    else the type's default. Hovering the name: its doc, type, default.
  - A field per type: numbers dragged (sliders with `@range`), angles in degrees, Vector2, a
    checkbox, enum and asset lists (textures, fonts, sounds, scenes, map layers; long lists
    searchable), colours rounded to the DS's 15 bits, NodePaths from this scene's nodes as
    relative paths, collision layers as named checkboxes (`@flags layers`, names from
    project.json), JSON for the rest. A drag or typing is one undo step when the field lets go.
  - Hints are `///` tags (`@range`, `@flags layers`, `@group`, `@multiline`), read by the doc
    extractor into docs.json (a bad tag is an error): nothing reaches the ROM. `@group` folds
    ("Ordering", "Shape", "Collision", "Floor", "Limits", "Drag", "Smoothing").
  - A node inside an instance is edited the same way, written as overrides on the instance.
- **Step 3d, part 1: building a scene's tree (done 2026-11-26):**
  - Commands (`editor/document/`, on `TreeEditCommand`, which snapshots the node list and
    connections for undo): `AddNodeCommand` (last child, a type or an instance, name made unique:
    coin, coin2), `DeleteNodeCommand` (with its branch and their connections), `DuplicateNodeCommand`
    (the branch, and the connections from inside it), `MoveNodeCommand` (another parent or place
    among siblings; paths and connections follow). Path rules in `scene_paths`. A command may say
    which node to select after it (`selectAfter`). A command that changes nothing (a node dropped
    where it was) leaves no undo step and doesn't mark the scene changed.
  - `TypeCatalog` (`editor/project/`): every type with bases, properties (type, default),
    signals, methods, enums and their docs, from the game's `build/registry.json` and
    `build/docs.json`; a game not built yet gets the engine's own registry and docs read from its
    sources.
  - The add-node dialog (`AddNodeDialog`, Ctrl+A): search (exact and prefix matches first), the
    inheritance tree with abstract types as headings and game types marked #, recent picks, the
    doc beside the list, all by keyboard. New scene (Ctrl+N) opens an untitled tab, Godot's way
    (editor-plan.md, section 11, P3): the Scene panel offers its root (2D scene, 3D scene, User
    interface, or any type through the same dialog), and the first save asks its name. Play with
    an untitled scene asks its name first; Play in a game with no start scene offers the open
    one (written to project.json). A game with no scenes opens with an untitled tab. Instancing a
    scene or a map: `InstanceSceneDialog` (Ctrl+Shift+A). Duplicate Ctrl+D, delete Del.
  - The tree panel: a right-click menu (the same commands), drag a node onto a row's upper or
    lower quarter to put it before or after, onto its middle to make it a child.
  - Nodes inside an instance can't be added to, duplicated or deleted (their own scene's to
    change); adding with one selected adds under the instance.
- **Step 3a'', reference docs (done 2026-11-26):** registered types and members are documented
  with `///` blocks on their declarations (headers, or a game's .cpp): the first sentence is the
  summary (tooltips, lists), the rest the details (units, range). `duality/asset_pipeline/source_code/doc_extractor`
  reads them, taking what counts from the `DL_TYPE` lists themselves (an accessor's doc is on its
  getter) and `DL_ENUM` values (`///<` trailing works too). `dlscene --docs` writes
  `build/docs.json` beside `registry.json`; a game's undocumented types and members are one
  warning line. The engine's are a failing test (`every_registered_engine_member_has_a_doc`): all
  24 types, their properties, signals and methods, and 5 enums are documented. The pedagogical
  `//` comments stay. The platformer's game types are documented as the example.
- **Step 3c, the canvas (done 2026-11-26):** the scene tab shows the scene, drawn and edited
  (`editor/canvas/`):
  - **The preview** (`PreviewScene`): the active scene in the real engine. Its text is converted
    in the editor's mode and loaded into a `SceneTree` in editor mode; it is rebuilt after every
    change (command, undo, redo), and during a drag the canvas moves the live node instead. One
    preview, the active tab's (the engine has globals). The editor links the engine without either
    platform folder; `preview_platform.cpp` is its platform layer (a `DisplayEmulator`, no input or
    sound; `core::panic` throws `EnginePanic`, shown as a problem instead of closing the editor).
  - **The game's assets without building it** (`editor/project/ProjectAssets`): game types from
    `build/registry.json`, fonts (`RuntimeFont`), art (`RuntimeTexture`), maps (`RuntimeMaps`:
    tile sets, layers, the maps' scenes), all converted in memory (`duality/asset_pipeline/`). A texture
    drawn by game code (procedural), which the editor can't run, gets a placeholder of its size
    (`placeholderArt`, sizes from registry.json): a pink striped frame. The converter's editor mode
    now also checks Scene and Sound values without setting them (no scenes registered, no sound).
  - **World view** (default): the editor draws the tree itself (`CanvasItems`: sprites, backgrounds,
    tile layers, labels, markers, in the engine's draw order; pixels from `texture_pixels.h`),
    with the grid, the axes and both screens' views as frames (pink top, cyan bottom). Pan: middle
    mouse or Space + drag; zoom: wheel toward the cursor; F frames the selection.
  - **Screens view** (Tab): the engine's `Renderer` and the display emulator, exactly the two DS
    screens; clicking picks the sprite through the OAM owners. **Text**: what Save writes.
  - **Tools** (`TransformTool`): Q select (drag to move), W move (axis arrows), E rotate (ring;
    whole degrees, Shift 15), R scale (axis squares and both); arrows nudge 1 px, Shift by the grid.
    Snapping to the grid (8 px) is on by default, Ctrl inverts it; positions are always whole pixels.
    A click without a few pixels of movement changes nothing. Values are written as the file says
    them (whole pixels, degrees, scales rounded to fx12) by one `SetPropertiesCommand` per drag.
  - **Instances:** a click selects the instance a node belongs to (a coin, not its sprite;
    `instanceRootPaths`). Editing a node inside an instance writes an override on the instance node
    (`"overrides": { "Objects/Coin_2": { "position": [168, 312] } }`), Godot's way; the instanced
    scene or map is never touched. The inspector shows such a node's overrides, each removable.
    Tile layers and backgrounds aren't picked by a click (select them in the tree).
  - Checked: a coin of the platformer's map moved on the canvas, saved, and seen in the PC host.
    Not yet: box select, click-cycling, rulers (3d with multi-select). Gizmos: step 3e.
- **Step 3b, the editor program (done 2026-11-26):** `editor/` (a top-level layer above
  everything; nothing depends on it), built by `editor.mk` (`tools\editor.cmd [GAME_FOLDER]`):
  - `editor/document`: `SceneDocument` (a SceneFile with its comments, the node tree from parent
    paths, the selection), `SceneCommand` + `UndoHistory` (one history per scene; saving marks a
    point, doesn't clear it), `SetPropertyCommand`, `RenameNodeCommand` (descendants' parent paths
    and connections follow; NodeRef paths not yet), `OpenScenes`. Plain C++, in the unit tests.
    Save writes the canonical text only if something changed (an untouched scene stays byte for
    byte; checked on the platformer), through a temporary file and a rename.
  - `editor/app`: `EditorApp` (SDL3 window, ImGui docking with a default layout, menus, scene
    tabs, "unsaved changes?" on close and quit), `AppCommandList` (every action a command with a
    shortcut; menus and the palette use the same list), `CommandPalette` (Ctrl+Shift+P),
    `EditorSettings` (the project list's records and scan folders, and the layout, in
    SDL_GetPrefPath), `OutputLog`. With no game open the window shows the project list
    (`editor/panels/project_list_view.h`, docs/editor-plan.md section 11); its New game makes an
    empty game anywhere (`editor/project/project_list/new_game.h`). Such a game's Makefile names no
    engine path: the editor passes its own, and the game's build.cmd / run.cmd read the folder the
    editor records at each start (`engine_folder.txt` in SDL_GetPrefPath). A game with no scenes
    builds and runs with empty screens.
  - `editor/panels`: Scene (tree; F2 / double-click rename; 3d: add, delete, duplicate, drag to move), Inspector (properties as JSON text,
    committed on Enter or losing focus; typed fields in 3d), Scenes, Output. The focused panel
    has a pink border and the pink tab overline; panel keys reach only the focused panel.
  - `editor/project`: `EditorProject` (project.json, scenes/).
  - Shortcut scopes as planned, with one refinement: Ctrl+S, Ctrl+Q and the palette work inside
    a text field; Ctrl+Z / Ctrl+Shift+Z there undo the typing (the field's own undo), elsewhere
    the scene's.
- **Step 3a, engine work for the editor (done 2026-11-26):**
  - `Marker2D` (`nodes/2d/canvas/marker2d.h`): a named point; the map converter makes one for each
    object without a class.
  - **Point lists:** `PropType::PointList` (a `PointList` view, `core/math/linalg/vector2.h`), up to 31
    points, stored inline (a count byte, 8 bytes a point: the scene format's size byte allows
    variable sizes; `scene_format::sizeFits`). `CollisionObject2D`'s `"polygon"` uses it.
  - **Canonical scene files** (`duality/asset_pipeline/scenes/scene_file.h`): read with comments (each block of
    `//` lines stays with the node below it; blank lines between nodes kept), written in one
    layout (a node per line, wrapped before `props` past 120 columns). Properties keep their
    order (decided: file order; comments kept). `dlscene --format FILE...` rewrites files.
  - **`project.json`** (`duality/asset_pipeline/project/project_file.h`, `dlproject`), above; `"console"`: see
    "The console: DS or DSi" under phase 15.
  - **Runtime textures** (`duality/asset_pipeline/art/runtime_texture.h`): art converted in memory becomes a
    `Texture` that `Texture::find` sees, as compiled art does; `loadArtFolder(root)`.
  - **Editor mode:** `convertSceneForEditor` (scene_converter.h) with a `GameTypeTable` read from
    `registry.json`: game types become their nearest engine base, their own properties stay in
    the file, mistakes are reported and left out while the rest loads; NodeRef paths and
    connections are checked, never set. `SceneTree::setEditorMode(true)`: no `onEnterTree`,
    `ready`, `onExitTree` or autoplaying sound. DS cost: one bool in the tree and one test per
    node entering it (no per-frame work).
- **Editor:** Dear ImGui (docking branch) on SDL3, linked with the engine and the PC host.
  Canvas with both screens and the gap (drawn by the real renderer), scene tree panel,
  registry-driven inspector, move/rotate/scale handles, collision shape editing, undo/redo,
  **Play here** (PC host) and **Play in melonDS** (build and launch).
- The emulator remains the reference, especially for CPU timing.

## Phase 4: spawning, signals, collision (first game)

> **Design (agreed 2026-11-24):** [spawning-signals-collision.html](learning/spawning-signals-collision.html),
> with interactive pool, signal and overlap simulations. The game is **Catcher** (`examples/catcher`).

- **Spawning:** reusable objects are scene files, instanced by `ScenePool<T>` with the normal
  loader into fixed slots taken from scene memory in the owner's `ready()` (slot size = the
  loader's computed need). `spawn(parent)` returns `T*`; a full pool panics. A scene file names
  the scene to instance through the `Scene` property type.
- **`queueFree()`:** recorded once per node, applied at the end of the frame (after the overlap
  pass): the node leaves the tree; a pool instance's root is destroyed and its slot freed; a
  level node's memory is reclaimed at the next scene change.
- **Signals:** typed members `Signal<Args...>`, connected to member functions
  (`connect<&T::method>(target)`) or free functions. Connection records come from a fixed pool
  and sit in two intrusive lists (the signal's and the target node's), so destroying either end
  disconnects; no node is destroyed during an emit. Global signals serve as the event bus. Scene
  files list `"connections"` (from, signal, to, method), checked by the converter and connected
  by the loader before `ready()`. Registry: `DL_SIGNAL`, `DL_METHOD`.
- **Collision classes, as in Godot:** `CollisionObject2D : Node2D` holds the shape (inline:
  circle or axis-aligned rectangle; global position and scale apply, rotation ignored), `layer` /
  `mask` bits and registration with the overlap pass. `Area2D : CollisionObject2D` adds the
  detection signals; A is told about B when `A.mask & B.layer`. Physics bodies come later as
  `PhysicsBody2D` siblings of `Area2D` (see TODO).
  An overlap pass after `propagate()` tests all pairs and emits `areaEntered` / `areaExited`
  for pairs that started or ended; 64-bit products for squared distances.
- **Random:** PCG32, Lemire's unbiased range; identical sequences on DS and PC.
- **Built in 4a** (`core/random.h`, `nodes/tree/scene_pool.*`, `Node::queueFree`, `SceneTree::applyFrees`):
  - The loader's pass 1 is `checkScene()` (memory needed, root type). A pool runs it once in
    `init()`; spawns skip it (measured on the DS: 89 -> 65 µs per spawn of fruit.scene).
  - `applyFrees()` runs after `propagate()`: phase 1 detaches each queued node unless an
    ancestor is queued too; phase 2 destroys pool instances in the detached subtrees, innermost
    first, so nothing is touched after it is destroyed.
  - Nodes get their global transform when they enter the tree (`addChild` into the tree,
    `setRoot`, `loadScene`), so `ready()` sees the right position.
  - PC hot reload: saving any scene file restarts the running scene (it may instance it).
  - `platform::ticks()` / `ticksToMicros()`: a high-resolution clock for measuring code
    (DS: timers 1+2 cascaded at 33.5 MHz, timer 3 being dswifi's in link builds; PC: SDL nanoseconds).
- **Built in 4b** (`nodes/object/signal.*`, registry, format version 2):
  - `SignalBase` holds the list; `Signal<Args...>` adds typed `connect<&T::method>(node)`,
    `connect<&function>()`, `disconnect`, `isConnected`, `emit`. A record stores the handler as
    a function pointer cast to `void (*)()` and cast back by the typed `emit` (a round trip is
    defined behaviour). Records: 32 B on the DS, `DL_CONNECTIONS` = 256 by default.
  - Every node has `incoming_` (+4 B on the DS: `Node` is now 40 B); `~Node` and `~SignalBase`
    remove records. Disconnecting during an emit marks the record; the outermost emit sweeps.
  - `DL_TYPE` takes `DL_FIELD`, `DL_SIGNAL`, `DL_METHOD` in any order (each converts to a
    `registry::detail::Member`; constexpr `countOf` / `pick` build the three tables).
    `TypeInfo::findSignal` / `findMethod`. Argument lists are identified by the address of
    `signatureOf<Args...>` (an inline variable template: one object per list in the program).
  - Scene format version 2 appends `u16 count` + `{u16 from, u32 signal, u16 to, u32 method}`;
    pass 1 checks names and signatures, the loader connects after resolving NodeRefs. The
    converter reports unknown signals/methods with suggestions and mismatched arguments as
    `signal fired(int) and method onTouched(Emitter&) must take the same arguments`.
- **Built in 4c** (`nodes/2d/physics/area2d.*`):
  - `CollisionObject2D` (enum `CollisionShape` Circle/Rect, `radius`, `halfSize`, `layer`,
    `mask`) and `Area2D` (`areaEntered` / `areaExited`, `Signal<Area2D &>`). Scale = the product
    of the node's and its Node2D ancestors' scales (absolute); rotation ignored.
  - `CollisionWorld` (renamed `PhysicsServer` in phase 12) lives in `SceneTree` (`collisions()`, now
    `physics()`); the app loop runs `update()` after
    `propagate()`, before `applyFrees()`. Objects register in `engineEnterTree` and are kept
    in a list in registration order, so pairs come out sorted and events are ordered the same
    on DS and PC. Pairs: fixed arrays of `DL_OVERLAPS` (128). Ended pairs are emitted, then
    new ones; each is re-checked first, since handlers may remove nodes. An object leaving
    the tree tells its detectors at once; one destroyed while registered is removed silently.
  - Engine hooks: `Node::engineEnterTree` / `engineExitTree` run just before `onEnterTree` /
    just after `onExitTree`; `engineProcess` (6b) just before `process`. Engine classes
    (Sprite2D, CollisionObject2D, AnimatedSprite2D) use them, so a game subclass overriding
    `onEnterTree` or `process` without calling the base breaks nothing.
  - PC host: F2 draws shapes (green; yellow while in a pair). Quitting unloads the scene before
    `SDL_Quit`: left to `exit()`, the global scene tree was destroyed after the host's sprite
    engine (a function-local static), and the sprites' texture releases reached a dead object.
- Score and lives use debug text for now (replaced by Labels in step 5c).

## Phase 5: text (the first of the gaps before the editor; done)

> **Design (agreed 2026-11-24, revised the same day for variable-width text):** [text.html](learning/text.html),
> with a font comparison and a simulation of labels drawn into tiles. Decided 2026-11-24: fill the
> gaps (text, imported art, sound, title scene and tweens, save data) before the editor, each
> with its own design.

- **Why DS text often looks cheap** (and what we do about it): a console font (`font8x8`, heavy
  8x8 glyphs), fixed width, one colour with hard edges, an 8-pixel grid. Labels use a
  variable-width pixel font with a baked outline or shadow, at pixel positions.
- **Layers:** BG0 = debug text (bottom screen), BG1 = labels, both priority 0; sprites move to
  priority 1, so text is in front of them; BG2/BG3 are the image layers (6c), behind the sprites. Background VRAM:
  bank B (top), bank C (bottom). 4bpp tiles, 16 background palettes per screen.
- **Debug text:** `font8x8` (characters 32-126) as 95 fixed tiles on BG0 (tile = character - 32,
  so a space is the blank tile 0), one map entry per character, palette 15; `debug::printAt` keeps its interface and writes into a RAM copy of the
  map. The libnds console is removed, so DS and PC draw text from the same data.
- **Labels: text drawn into tiles.** Each label owns a strip of tiles, allocated from its
  screen's 1023 BG1 tiles, sized to the text (grown when needed, freed on leaving the tree). When
  its text, font, colours or position within a cell change, the CPU redraws its glyphs into the
  strip (RAM, copied in VBlank); the map entries point at the strip. Later labels win per cell.
- **`Label : Node2D`:** pixel-exact world position (the strip starts at the cell holding the
  text's left edge; glyphs drawn at the offset); the screen is the one its global y falls on;
  rotation and scale ignored. `align` Left / Center / Right about the position; y is the line's
  top. `text`: one line, at most 47 characters (48 bytes in the node), 256 px; `setText(fmt,
  ...)` formats, and does nothing if the text is unchanged; clipped at the screen edges.
  `font` by name; `color` (ink) and `outlineColor`, rgb15. Each (ink, outline) pair takes one
  of palettes 0-14 on its screen, reference-counted; a 16th pair panics.
- **Fonts:** BDF files converted at build time (printable ASCII for now) with the style baked
  in (plain, drop shadow, 1-pixel outline): per glyph a 2-bit image (ink 3, edge 2) and an
  advance. Drawing rule: OR, which keeps ink over a neighbour's edge since 2 | 3 = 3. Default
  font **Ark Pixel** (TakWolf, OFL 1.1, 2026-11-10 release; 12 px: caps 9 px, line 12 px, 14 with
  outline; 10 px also available), BDF files vendored unmodified in `third_party/`.
- **New property types:** `String` (a `const char*` into the scene data), `Color` (`uint16_t`
  rgb15, written `"#rrggbb"`), and fonts by name.
- **Building:** changed labels redraw their strips during render; the 32x24 map of each screen is
  rebuilt every frame (stateless, tested on the PC); `present()` copies changed strips and maps
  in VBlank. The PC's software sprite engine gains background layers composed by priority.
- **Built in 5a:**
  - `DisplayState`: per screen `BgMap bg[2]` (32x24 entries; `bgEntry(tile, palette, flipX,
    flipY)`), with `BG_PRIORITY` and `SPRITE_PRIORITY` shared by both platforms.
  - `render/text/debug_text.*`: the font as 4bpp tiles (`buildFontTiles`), uploaded by
    `debug_text::init()` (called by `app::run` after `platform::init`), and `debug::printAt`
    writing map entries (wraps at the right edge, `\n` starts a row, unprintable characters
    become `?`). The renderer copies that map into the bottom screen's BG0 each frame.
  - DS: banks B/C as background VRAM (maps at 0 and 2 KB, BG0 tiles at 16 KB, BG1 tiles at
    32 KB), cleared at start-up with 16-bit writes; `present()` compares each map with what VRAM
    holds and copies only changed ones after VBlank; sprites at priority 1. libnds' console is
    gone (nothing in duality uses `printf` to the screen any more).
  - PC: `DisplayEmulator` keeps background tiles and the 16x16 background palette (entry 0 =
    backdrop) and composes layers and sprites by priority; its console grid is gone (`drawText`
    remains for the PC-only overlays).
  - Seen in melonDS and the PC host: debug text in front of sprites, the same on both; node_tree
    still about 4% CPU. 110 PC tests.
- **Built in 5b:**
  - Property types `String` (`const char*`, in the scene's string table), `Color` (a struct
    holding rgb15, so the registry can tell it from an int; `"#rrggbb"`) and `Font` (`const
    Font*`, by name), through the registry, format, loader, writer, converter and registry export.
  - Fonts: `fonts/NAME.font.json` (`{"source": "x.bdf", "style": "outline"}`), the engine's in
    `fonts/` and the game's in its own `fonts/` (`FONTDIR`). dlscene bakes them into a generated
    `fonts.cpp` (one global `Font` each, glyph images at 2 bits per pixel), for the ROM and for
    the PC host; scene files are checked against the font names. The engine ships `ark12`
    (outline, the default), `ark12_shadow` and `ark10` (outline), about 2 KB of glyphs each.
    The BDF parser stops once it has all of ASCII: 0.03 s instead of 0.8 s for Ark Pixel's
    26,000-glyph files.
  - `Label`: `text` / `setText`, `format(fmt, ...)` (printf-style; a separate name, so a '%' in
    plain text is never read as a format), `align`, `font`, `color`, `outlineColor`.
    `render/text/label_text.*` does the rest from the renderer: screen from global y, layout from
    the glyphs' pixel extent, palette slot per (ink, outline) pair, a first-fit strip of tiles
    (grown when needed), drawing into a RAM copy of the tiles, and the map entries. Drawn tiles
    go to `DisplayState::labelTiles` (one span per screen) and are copied in VBlank before the maps.
  - DS: bank B must be mapped with `VRAM_B_MAIN_BG_0x06000000`. Plain `VRAM_B_MAIN_BG` means
    the second slot (0x06020000), so 5a's top-screen layers had no memory behind them; it
    didn't show until labels drew on the top screen (debug text is on the bottom).
  - node_tree has three labels (title, a shadowed caption over the ring, a right-aligned
    10 px line). 122 PC tests.
- **Built in 5c:**
  - Catcher's text is Labels: score and best in the top screen's corners, lives at the top of
    the bottom screen, a 10 px hint under the paddle, and a hidden `gameOver` Node2D holding
    three lines (title, result, "play again") that the game shows by making it visible. Only
    the Select statistics remain debug text.
  - `RenderStats` counts `labels`, `labelsRedrawn` and `textMicros` (time spent on labels in
    the frame); Catcher's statistics show them with the peak.
  - Measured on the DS (melonDS): the first version drew pixel by pixel, testing each target
    pixel for "empty?": 4.5 ms for the 4 strips of the game-over frame. Now glyph pixel values
    are ink 3, edge 2, so OR alone keeps ink over edges; rows are expanded 8 pixels at a time
    into one 32-bit tile row (a 256-entry table) and ORed in; the text's width is measured
    when it changes, not every frame. Result: 99 µs per frame for 7 labels with no redraws
    (0.6% of a frame), 1.1 ms for all 7 strips at once, about 150 µs per redrawn label.

## Phase 6: imported art

> **Design (agreed 2026-11-24):** [art.html](learning/art.html), with a simulation of the conversion,
> palette slots and animations, using the owner's own sprites (MIT). Based on a survey of 86
> `.aseprite` files from earlier jams:
> - almost all are RGBA;
> - sizes are often not sprite sizes;
> - many have more than 15 colours;
> - many have many layers;
> - the animated ones keep one animation per layer, with no tags.

- **Formats:** Aseprite (`.aseprite` / `.ase`, read with cute_aseprite) and PNG (indexed or
  RGBA, read with LodePNG), both vendored in `third_party/`. A PNG is a single frame.
- **Conversion, at build time, by dlscene into a generated `art.cpp`:**
  1. Flatten the visible layers (normal blending); reference layers are never included.
  2. Alpha below 50% becomes transparent and above becomes opaque, with a warning if any pixel
     was partial.
  3. Convert colours to 15-bit and collect them over all frames into a sorted palette.
  4. Choose the format: ≤ 15 colours gives 4bpp; ≤ 255 gives 8bpp; more is an error.
  5. Pad to the smallest hardware sprite size, with the art centred.
  6. Store 8×8 tiles in hardware order, per frame.

  Larger than 64×64 (either way): a background texture instead (6c): 8bpp, first frame only;
  8×8 cells, each distinct one stored once (also when it repeats flipped), and a map of tile
  numbers (1-based; 0 is an empty cell) and flips. More than 1023 distinct tiles is an error.

  Files cute_aseprite can't read (Aseprite 1.3 tilesets) give a clear error, not a crash.
- **Palettes: one per texture**, reference-counted slots per screen, as for label colours. 4bpp
  textures use the 16 palettes of the normal sprite palette memory. 8bpp textures use
  **extended palettes** (16 × 256, banks F for the top screen and I for the bottom), switched on
  for both screens. Extended palette 0 is the shared palette of procedural textures
  (`render::setPalette`, unchanged for games). Identical palettes share a slot.
- **Animations, decided per file:**
  - tags give one animation per tag (visible layers flattened);
  - no tags, several frames and several top-level layers (or groups) give one animation per
    layer, frames from its first to its last cel, regardless of visibility;
  - no tags and one layer give one animation over all frames;
  - a single frame is a still.

  Durations are converted to frames at 60/s (rounded, at least 1). All frames of a texture are
  in VRAM while it is used, so a frame change only changes the OAM tile number.
  `Sprite2D.frame`; `AnimatedSprite2D` (`animation`, `playing`, `speed`, `finished`) in 6b.
- **Names and folders:** art is found recursively under `ARTDIR` (default `art/`). A texture's
  name is its path there without the extension: `art/characters/robot.aseprite` is
  `"characters/robot"`. dlscene checks texture names in scene files.
- **Storage:** compiled into the ROM (the whole ARM9 program is loaded into RAM). NitroFS
  later, for large games.
- **Built in 6a:**
  - `third_party/cute_aseprite` and `third_party/lodepng`, compiled once in
    `duality/asset_pipeline/art/art_libraries.cpp`. cute_aseprite's assertions throw, and the converter
    reports them as an error for that file.
  - `duality/asset_pipeline/art/art_converter.*`:
    - reading, with our own flattening (visible layers, no reference layers, linked cels,
      layer and cel opacity) and the per-file animation rules;
    - baking (alpha, rgb15, sorted palette, 4/8bpp, padding, tiles, frame ticks);
    - `findArtFiles` / `artName`;
    - `artToCpp`.
  - dlscene `--art-out FILE --art-root DIR` (an art-only run, finding files itself, so names
    may contain spaces). With `--out`, `--art-root` gives the names that scene files may use.
    Duplicate names and clashes with code-made textures are errors.
  - `duality.mk`: `ARTDIR` (default `art`), `build/art.cpp` for the DS and the PC host.
  - Sprite VRAM is allocated by the engine (`core/memory/block_allocator.h`, first fit, 128 B
    blocks) on both platforms, replacing libnds' `oamAllocateGfx`, so a texture's frames sit in
    one run. Frame i starts at block `first + i * spriteBlocks(...)`.
  - `DisplayState`:
    - `SpriteFormat` (Bpp8, Bpp4);
    - `OamEntry::format` and `palette`;
    - `spriteBytes` / `spriteBlocks`.
  - Platform:
    - `uploadTiles(..., format, frames)`;
    - `setSpriteExtPalette`;
    - DS: banks F and I as extended sprite palettes, `oamInit(..., true)`, palette changes kept
      in RAM and copied in VBlank with the bank mapped to LCDC for the copy;
    - PC: the display emulator draws 4bpp and extended palettes.
  - `Texture::fromData`, `TextureData`, `format()`, `frameCount()`, `tiles(screen, frame)`,
    `paletteSlot(screen)`.
  - `render::setPalette` now writes extended palette 0.
  - `examples/gallery`: ten of the owner's Aseprite files in subfolders of `art/` (PNG
    reading is covered by the tests). Eight 4bpp textures take 7 slots on the top screen (the enemy and the base share
    one). Two 8bpp textures use extended palettes; a procedural checkerboard uses palette 0.
    One 4bpp sprite rotates. Identical on DS and PC.
  - 144 PC tests.
  - Found: `DS/crosshair.png` has an opaque magenta background: the old colour-key convention
    of DS libraries (NightFoxLib). Decided 2026-11-24: the converter takes files as they are (no
    colour key). Its `.aseprite` is drawn on an opaque magenta layer too, so the gallery uses
    RadarDefender's crosshair, which has real transparency.
- **Built in 6b:**
  - `TextureData` carries each frame's duration in frames (`frameTicks`) and the animations
    (`TextureAnimation`: name, first frame, count, `AnimationDirection`). The converter writes
    them.
  - `Sprite2D.frame` (a property; out of range shows frame 0); the renderer picks the frame's
    tiles: block `first + frame * spriteBlocks(...)`.
  - `Node::engineProcess`, called by the tree just before `process()`.
  - `AnimatedSprite2D` (`nodes/2d/canvas/animated_sprite2d.*`):
    - properties `animation` (a name; "" is the texture's first animation, or all frames),
      `playing`, `loop` and `speed` (fx12), and the signal `finished`;
    - `play(name)`, `stop()`;
    - forward, reverse and ping-pong (the end frames not repeated);
    - an unknown name stops with a message listing the texture's animations.
  - The gallery's `robot_anim` plays Walk; A switches between its layers Idle, Walk and Jump.
    Seen on the DS (melonDS, two poses a second apart) and the PC host (Jump).
  - 151 PC tests.
- **Built in 6c** (design: [art.html](learning/art.html) section 8, with a simulation of the window):
  - Image layers BG2 (`Front`) and BG3 (`Back`): 8bpp tiled, priorities 2 and 3, behind all
    sprites. Per screen one pool of 1024 tiles (64 KB at 64 KB in banks B / C, tile 0 blank),
    shared by both layers; maps 64×32 at 4 KB and 8 KB. Extended background palettes in bank G
    (top, slots 2-3) and H (bottom); each image palette is written to both slots, so an image
    may be on either layer. Palette changes are copied in VBlank, like the sprites'.
  - `Background2D` (`nodes/2d/canvas/background2d.*`): `texture`, `layer`, `screens`; position = top-left
    corner; rotation and scale ignored. One image per layer and screen (one fine scroll per
    layer); a second overlapping one hides the first (`RenderStats::hiddenBackgrounds`).
    A sprite texture on a `Background2D`, or a background texture on a `Sprite2D`, panics.
  - Converter: background textures (`BakedArt::background`, `map`, `tileCount`); `TextureData`
    gains `kind`, `tileCount`, `map` (sizes now `uint16_t`).
  - Renderer: the window (see "DS renderer", item 6). Platform: `uploadImageTiles`,
    `freeImageTiles`, `setBgExtPalette`; DS copies a window only when its version changes; the
    PC host draws image layers.
  - Considered: bitmap layers (16-bit, 96 KB per screen-sized image, no reuse of tiles, no path
    to tilemaps); the whole image in the hardware map (wraps at its edges, at most 512×512).
  - Gallery: the owner's 256×192 frame (15 distinct tiles) behind the top screen; a 1200×700
    "game over" screen (299 distinct tiles of 13,200 cells) on the bottom one, scrolled with the
    D-pad. Clipping checked at (100, 44) on DS and PC.
  - 163 PC tests.
- **Later:**
  - incremental window rebuild: treat the 64×32 hardware map as a ring (the hardware's own
    wrap-around scrolling) and, when the image crosses a cell, write only the new column (25
    cells) or row (33 cells) instead of all 825; about 25× cheaper per crossing (today ~200 µs
    per crossing, ~25 µs per frame on average at 1 px/frame). Clipping at the image's edges
    then needs its own handling (blank cells written as the edge comes into view). Do it if a
    game scrolls a lot, and together with tilemaps, which need the same streaming;
  - tilemaps on the image layers;
  - parallax (a scroll factor), images in front of sprites, images needing more than 1023 tiles
    (loading tiles while scrolling);
  - images larger than 64×64 as several sprites;
  - palette swaps (keeping the palette order of indexed files);
  - streaming only the current frame to VRAM;
  - Aseprite tilesets.

## Phase 7: sound and music

> **Design (proposed 2026-11-24):** [sound.html](learning/sound.html): the DS's sound hardware, Maxmod,
> modules versus recordings, the build, a listening test of the conversion (CC0 sounds by
> Kenney), channels at run time, the API and the PC host. Test material: Kenney's CC0 packs
> (Interface Sounds, Impact Sounds, Digital Audio, Music Jingles; all OGG) and sauer2's CC0 XM
> songs from OpenGameArt.

- **Library: Maxmod on both platforms.** DS: BlocksDS' `arm7_maxmod.elf` replaces
  `arm7_minimal.elf`, and the ARM9 links `libmm9` (~2.5 KB). Maxmod plays modules and effects on
  the ARM7 (16 hardware channels), so the ARM9 frame budget is untouched. PC host: Maxmod's
  **headless** build (its own software mixer, from the source, vendored in
  `third_party/maxmod`, ISC) fed into an SDL3 audio stream, with the same soundbank, so IDs,
  module playback and loops are the same on both.
  Considered: libnds `soundPlaySample` (no music), libxm7 (XM only), our own mixer.
- **Music is tracker modules** (`.xm`, `.it`, `.s3m`, `.mod`): sauer2's songs are 7-9 KB; a
  2-minute recording would be 5.3 MB. Recorded music (streaming from NitroFS) later.
- **Effects:** WAV, OGG, MP3, decoded at build time by dlscene (dr_wav, stb_vorbis, dr_mp3:
  single-header, public domain), made mono and resampled down to at most 22,050 Hz, 16-bit,
  written as WAVs into `build/`; `mmutil` packs them with the modules into `soundbank.bin`.
- **Names and folders:** `sounds/`, recursive; a sound's name is its path without the extension
  (`"music/dark"`, `"fruit/catch"`). dlscene checks sound names in scene files.
- **Storage:** the soundbank is compiled into the ROM (a generated `sound.cpp` with the bank and
  a name -> ID table). NitroFS later.
- **API:** `AudioStreamPlayer` (Godot's node): `stream` (a sound name; a module plays as music),
  `volume`, `pitch` (fx12, 1 = as recorded), `autoplay`, `loop`, `playing`, `play()`, `stop()`,
  `fade`, `jingle`, signal `finished`; stops its sound on leaving the tree; reused (`play()` again
  restarts it), not one node per effect. `audio::play(name, volume, pitch)` for one-off effects
  (most effects). Effects are marked interruptible (`mmEffectRelease`).
- **Music changes:** one music player (Maxmod's), so a change is fade out then fade in over N
  frames (`audio::playMusic(name, frames)`, `audio::stopMusic(frames)`; the node's `fade`), by
  ramping `mmSetModuleVolume`. True cross-fades between full songs aren't possible with Maxmod
  (its second, jingle, player takes ≤ 4-channel modules); they come with streamed recordings.
- **Stings:** module jingles play on Maxmod's jingle player over the music, which is lowered
  meanwhile (ducking). Recorded jingles are ordinary effects.
- **Platform interface:** `platform::` functions for effects and music (start, stop, volume,
  rate), implemented with `libmm9` on the DS, headless Maxmod on the PC, and a recording fake in
  the tests.
- **First user:** Catcher (catch, miss, game-over jingle, music).
- **Steps:** 7a Maxmod on DS and PC, WAV and modules, `audio::play`, `playMusic` / `stopMusic`
  with fades; 7b OGG/MP3, mono, resampling; 7c `AudioStreamPlayer`, a `Sound` property type,
  jingles with ducking.
- **Built in 7a:**
  - `duality/audio/audio.*`: `SoundEntry` / `SoundBankData` (registered by the generated
    `sound.cpp`), `audio::play`, `playMusic` / `stopMusic` with fades (fade out, then in),
    `music()`, `update()` once per frame (app loop), `init()` after `platform::init()`.
  - Platform: `initAudio`, `playEffect`, `startMusic`, `stopMusic`, `setMusicVolume`.
    DS (`platform/nds/audio.cpp`): `arm7_maxmod.elf`, `libmm9`, `mmInitDefaultMem`, each sound
    loaded on first use, effects released (interruptible). PC (`platform/pc/audio.cpp`): headless
    Maxmod (`third_party/maxmod`, compiled as C) mixing 8-bit stereo at 32,768 Hz into an SDL3
    audio stream, under the stream's lock. 30 mixing channels, not 32: headless Maxmod v1.25
    builds its channel mask as `(1U << n) - 1`, undefined for n = 32 (0 on x86: silence).
    `DUALITY_AUDIO_DUMP=file` writes the mix to a raw file, for checking.
  - Converter (`duality/asset_pipeline/sound/sound_converter.*`, dr_wav and stb_vorbis vendored): finds
    `SOUNDDIR` (default `sounds`), decodes WAV/OGG, mono, resamples to ≤ 22,050 Hz, writes 16-bit
    WAVs under generated names (`s0001.wav`, `m0000.xm`); dlscene `--sound-out` runs mmutil
    (path via `cygpath` on Windows) and reads the IDs from its header, because effect IDs are
    sample numbers shared with modules' instruments and differ between the DS bank (`-d`) and
    the PC bank. Effects over 10 s get a warning. MP3 left for 7b.
  - Catcher: music fading in at the start, catch and miss sounds, at game over the music fades
    under a jingle; a restart fades the music back in. CC0 sounds (Kenney, sauer2) in
    `examples/catcher/sounds/`, credited. Soundbank: 138 KB (DS), 72 KB (PC; GBA format keeps
    8-bit samples).
  - Checked: the PC host's dump of 15 s shows the fade-in, the music, the two miss sounds, the
    fade-out under the jingle and silence after, at the right times. The DS ROM runs the game
    through a game over with the Maxmod ARM7 program (melonDS); its audio not yet heard.
  - 171 PC tests.
- **Built in 7c:**
  - `AudioStreamPlayer` (`nodes/audio/audio_stream_player.*`): `stream` (a `Sound` property),
    `volume`, `pitch`, `autoplay`, `loop`, `jingle`, `fade`, signal `finished`, methods `play`
    and `stop`. An effect restarts on `play()` (one at a time), is not cut short, and ends after
    its length; music goes through `audio::playMusic` (stopping only if still its song); a
    jingle through `audio::playJingle`. Leaving the tree stops it (music fading over `fade`).
  - `PropType::Sound` (a `const SoundEntry*`, written by name, stored as its name's hash): in
    the registry, scene format, writer, loader and converter (checked against `--sound-root`
    in dlscene, against the compiled bank in the PC host); `registryJson` lists sounds.
  - Effect lengths: the DS's ARM9 can't ask Maxmod whether an effect still plays
    (`mmEffectActive` exists only off the DS), so the converter records each effect's length in
    frames (`SoundEntry::frames`) and the node counts `audio::frame()`; `effectFrames` scales by
    pitch. Deterministic on both platforms.
  - `audio`: `playMusic` takes a volume; asking for the song that is fading out turns the fade
    around (music carries across a scene change); a song that doesn't loop reports its end
    (`musicEnded`); `playJingle` / `stopJingle` / `jingleEnded` with ducking (the music to a
    quarter over 8 frames, back after). End checks wait 4 frames after a start: the ARM7 reports
    status a little late.
  - Platform: `playEffect` returns a handle (with `interruptible`), `stopEffect`,
    `musicPlaying`, `startJingle`, `stopJingle`, `jinglePlaying`.
  - Catcher: the music and the game-over jingle are `AudioStreamPlayer` nodes in its scene file.
    PC dump as in 7a; DS runs to game over. The jingle player itself was checked in headless
    Maxmod with a generated 4-channel MOD over the song (it plays, and reports its end).
  - 177 PC tests.
- **Later:** `AudioStreamPlayer2D` (panning from screen x); recorded music streamed from
  NitroFS; per-file settings (rate, 8-bit, IMA-ADPCM); song events as a signal; rebuilding
  sounds while the PC host runs.

## Phase 8: screen effects, transitions, tweens, buttons

> **Design (proposed 2026-11-25):** [transitions.html](learning/transitions.html): the DS's screen effects
> (master brightness, colour effects, windows, mosaic) with a simulation of their registers, a
> scene change frame by frame, an iris across both screens, the API, ownership, tweens, buttons.
> A title screen is an ordinary scene; it needs these three pieces.

- **Hardware, not drawing.** Each 2D engine has master brightness (to black or white, 17
  levels, the last stage), one colour effect (alpha blend, or brighten/darken chosen layers by
  BLDY), two windows (per-region layer and effect masks) and mosaic. All are registers written
  in VBlank, so they cost the ARM9 almost nothing. Fades go only to black or white: other
  colours would mean rewriting up to 40 KB of palettes per screen per frame.
- **`ScreenEffects` in `DisplayState`**, per screen: brightness (-16..16), colour effect (mode,
  targets, level), mosaic size, an optional cover (two windows from a 192-line table plus a
  version). The platform writes the registers; the PC host's display emulator applies the same stages with
  the DS's formulas.
- **Scene effects:** a `ScreenEnvironment` node (2026-11-28; first `screen::setBrightness`, `dim`,
  `setMosaic` calls, now engine-internal): brightness, fade, tint, mosaic, backdrop, echo; reset on a scene change.
- **Transitions:** `changeScene(name, Transition)`, run by `SceneTree`. "Out": the old scene runs
  without input, the music fades (unless `keepMusic`), the effect closes; once the screen is
  covered, the scene is swapped (uploads unseen, however long they take); "in": the new scene
  runs with input, the effect opens. A second request during "out" is ignored; during "in" it
  turns around. Kinds: fade (black/white, master brightness), mosaic (then fade), iris (one
  circle in world space across both screens), wipe.
- **Iris and wipe:** windows 0 and 1 mark the covered runs left and right of the circle on each
  line (exact despite the DS's 255-pixel window limit; X1 = X2 = 0 hides a window); inside,
  no layers and the backdrop darkened to black by BLDY 16. The edges change every line by one
  HBlank DMA per screen (WIN0H and WIN1H as one word) from the table, re-armed each VBlank.
- **One colour-effect unit per engine:** an iris or wipe takes it over and lifts a dim while it
  runs; fades leave it alone. (The backdrop as the cover would blacken every example's sky.)
- **Tweens (Godot's API, decided 2026-11-25):** an owner, separate from the targets:
  `createTween()` on a node (stops when the node leaves the tree) or `tree().createTween()`;
  steps `tweenProperty(target, "position", value, frames)`, `tweenInterval`, `tweenCallback`,
  `tweenMethod`; `parallel()`, `setLoops`, `setTrans(Trans::Bounce)` / `setEase(Ease::Out)`,
  signal `finished`. Properties by name through the registry (setters run), fixed point. A step
  is listed on its target node like a signal connection: a freed target drops the step, the rest
  carries on. Pools in the tree (`DL_TWEENS`, `DL_TWEEN_STEPS`). Runs after `process()`, before
  `propagate()`.
- **`Control : Node2D`** (the UI base): `size`, `focusMode`, `autofocus`; signals
  `focusEntered`, `focusExited`, `touched`. One focus in the tree; `ui_up/down/left/right`
  move to the nearest control in that direction; a tap focuses the topmost control under the
  stylus. Separate from `Area2D` (a topmost-wins point test, not overlap pairs); screen space
  once a camera exists. A child named `Focus` shows only while focused. No anchors
  or themes (containers came later, below).
- **`Button : Control`:** `disabled`, `focusSound`, `pressSound`, signal `pressed`
  (`ui_accept`, or lifting the stylus inside the tapped box).
- **`Range : Control`, `Slider : Range`, `HSlider`, `VSlider` (2026-11-28, Godot's):** Range
  (abstract) holds `minValue`, `maxValue`, `step` and `value` (fixed point; kept between the
  limits on a step, checked on entering the tree since a scene sets the value before or after
  the limits) and emits `valueChanged(fx12)`. Slider (abstract) draws nothing, like Button: a
  child named `Grabber` is moved along its box to the value (a configuration warning without
  one). The stylus sets the value where it touches and drags it while held, also outside the
  box (a new `Control::engineTouchHeld` hook from the GUI pass); the d-pad moves one step along
  it, the other direction moves the focus on. `editable`, `moveSound`. Tested.
- **`TextureButton : Button` (2026-11-28):** draws itself from one texture whose frames are its
  states (`frameNormal` 0, `framePressed` 1, `frameFocused` 2, `frameDisabled` 3; a frame the
  texture lacks shows 0), chosen over Godot's separate textures: one VRAM upload, a state change
  is a frame number. Pressed while the stylus holds it inside its box, or A while focused. With
  no `size`, its box is the texture's. `screens` defaults to Bottom (the stylus's). The renderer
  collects it like a Sprite2D: a collected sprite (and the PC host's OAM owner record) is now a
  Node2D with its texture, frame and screens. Tested.
- **`TextureProgressBar : Range` and import settings (2026-11-28):** the bar shows one of its
  texture's frames, the level nearest its value (frame 0 empty, the last full), chosen over a
  per-bar fill drawn at run time (a 64x8 bar with 17 levels: 4.3 KB shared by every bar, no
  CPU per change). The levels are generated by the art converter from one image of the full
  bar, by an **import settings** file beside it (`NAME.import.json`, Godot's `.import`):
  `{ "progressFrames": 17, "fill": "LeftToRight" }` (`duality/asset_pipeline/art/art_import_settings`;
  later also `ninePatch` and, for icon sheets, `frameSize` (F10c);
  docs/learning/art.html, section 11). It draws through the renderer like TextureButton; the texture
  upload both share is `nodes/2d/sprite_texture` (Sprite2D keeps its own). Tested, also
  end to end through dlscene.
- **`BoxContainer : Control`, `HBoxContainer`, `VBoxContainer` (2026-11-28, Godot's):** lay
  out their visible child Controls in tree order, each by its `size`, `separation` pixels
  apart, centred across; along the box, centred on the container when it has no size, else
  at `alignment` (Begin, Center, End). Other children stay put. Layout runs in `propagate()`
  when marked (entering the tree, a child added or removed through the new
  `Node::engineChildrenChanged` hook, or `queueSort()` after code changes a child's size or
  visibility), so it costs a flag check per frame and the editor's preview lays out the same.
  No size flags or expanding children yet. TextureButton and TextureProgressBar now take
  their size from the texture when it is set, so a container sees it. Tested.
  Anchors and themes are still out.
- **Input actions:** built-in `ui_accept` (A, Start), `ui_cancel` (B), `ui_up/down/left/right`;
  a game's own from an optional `input.json` (`{"jump": ["A", "Up"]}`), compiled in by dlscene;
  `input::pressed("jump")` (names hashed at compile time), `input::bind` to remap in RAM. Touch
  stays a position. Godot's get_action_strength / get_axis / get_vector are `input::strength`,
  `input::axis("left", "right")` and `input::vector(...)` (2026-12-02): buttons give 0 or 1, an
  action with Mic gives the microphone's level while no button is down; vector() shortens diagonals
  to length 1.
- **Autoloads: none for now.** Global data is C++ globals (static storage); music already
  carries across scenes. Later, when a game needs persistent nodes: `AUTOLOAD_SCENES` in a second
  subtree beside the current scene, with their own memory (Godot's `/root`).
- **First user:** Catcher gets a title scene (logo tween, Play/Credits buttons, iris into the
  game), a credits scene (the CC0 sound credits), a dimmed game over and a fade on restart.
- **Built in 8a:**
  - `ScreenEffects` in `DisplayState` (`platform/display_state.h`): brightness, colour effect
    (`ColorEffect`, `fx_target` bits = BLDCNT's first targets, level), mosaic.
  - `screen::` (`render/2d/screen_effects.*`): `setBrightness`, `dim` / `brighten` (default
    `Layers::Game`: images, sprites, backdrop; not Labels), `setMosaic`. Reset by the app loop
    before a scene change is applied; the renderer copies them into each frame.
  - DS: `writeEffects` in VBlank (MASTER_BRIGHT, BLDCNT, BLDY, MOSAIC, main and sub). Mosaic is
    enabled once on BG1-3 and on every sprite; the block size alone switches it. The panic
    screen clears all three, so a crash during a fade stays readable.
  - PC display emulator: each pixel records which layer drew it; layers and sprites read through
    screen-aligned mosaic blocks (sprite alignment to compare with melonDS in 8c); then the
    colour effect on target pixels (5-bit) and master brightness (6-bit), with the DS formulas.
  - Catcher dims both screens to level 10 over 20 frames at game over; the text stays bright.
    Same on DS (melonDS) and PC. 183 PC tests.
- **Built in 8b:**
  - `Transition` and `TransitionPlayer` (`nodes/tree/transition.*`): `Transition::fade(frames, Fade)`,
    `mosaic(frames, Fade)`, `.in(frames)`, `.keepMusic()`; the player's `closed()` (0..256)
    gives the effect: a fade's brightness `closed * 16 / 256`; a mosaic's blocks
    `1 + min(15, closed * 20 / 256)` with the fade over the second half. Over the scene's own
    effects: the brightness further towards the fade's colour wins, the coarser mosaic wins.
  - `SceneTree::changeScene(scene, transition)`: a cut wins at once; otherwise `start` (refused
    during another "out"), input muted, music faded over "out". `updateTransition` (app loop,
    after `process()`) sets the pending scene on the covered frame; `applySceneChange` loads it,
    opens ("in"), unmutes. The app loop lays `applyTransition` over each screen's effects.
  - `input::setMuted`: queries answer "nothing" while the state is still tracked (a key held
    through the mute isn't pressed again).
  - Catcher's restart: Start fades (20 frames), a tap pixelates (30 out, 20 in). Checked with a
    temporary slow mosaic: PC and melonDS show the same sequence (blocks, fade, swap, open).
  - 191 PC tests.
- **Built in 8c:**
  - `WindowMask` (`display_state.h`): per line one word, WIN0H | WIN1H << 16, the registers'
    own format (`maskSpan`, `inMaskSpan`), plus one entry for the HBlank after the last line;
    `ScreenEffects::mask` points at one (named `CoverTable` / `cover::` until 2026-11-26).
  - `Transition::iris(frames, centre, Fade)` (a world point; default between the screens) and
    `wipe(frames, Side, Fade)` (Left, Right, or Top / Bottom across both screens in world
    space). `window_mask::iris` / `window_mask::wipe` (render/2d/window_mask.h) compute a screen's table (radius from the farthest
    corner of either screen to 0, `hw::sqrt64`); `apply(DisplayState, ScreenLayout)` fills two
    buffers in turn and takes the colour effect (backdrop, level 16).
  - DS: libnds functions now where they exist (`setBrightness`, `bgSetMosaic` / `oamSetMosaic`,
    `BLEND_*`, `windowEnable`, `bgWindowEnable` / `oamWindowEnable(WINDOW_OUT)`, `dmaSetParams`,
    `dmaStopSafe`); registers directly only for BLDCNT / BLDY, the window effect bits and the
    window edges. A cover: line 0 written in VBlank, then an HBlank DMA (channels 0 and 1, one
    word into WIN0H + WIN1H, destination reset) re-armed every frame, after `DC_FlushRange`.
  - PC display emulator: inside a cover's runs only the backdrop, and only there the colour effect.
  - Checked with a temporary iris on (128, 96): the circle's centre measures line 96.1-96.2 in
    melonDS screenshots (scaled 3.78x) against 96.5 in the PC host, column 128.5 on both, so a
    write in HBlank applies to the next line, as on the GBA (in melonDS; not yet on hardware).
    Empty lines use X1 = X2 = 0 only (GBATEK: no window); X1 = X2 != 0 is never written.
  - 196 PC tests.
- **Built in 8d:**
  - `Tween` (`nodes/tree/tween.*`), Godot's API: `Node::createTween()` (stops when the node leaves
    the tree), `SceneTree::createTween()` (owned by no node); `tweenProperty`,
    `tweenInterval`, `tweenCallback<&T::m>`, `tweenMethod<&T::m>`; `parallel()`,
    `setParallel()`, `setLoops()`, `setTrans` / `setEase` (on the step just added, or the
    default before any), `kill()`; signals `finished`, `stepFinished`.
  - Values: int (and angles), fx12, Vector2, Color (per channel), bool (at the end); through the
    registry by name; a wrong name or type panics with the names. Interpolation rounds to the
    nearest step (an int 0 -> 10 over 5 frames is 2, 4, 6, 8, 10).
  - Curves `easeValue(Trans, Ease, t)` in fx12: linear, sine (the engine's table), quad, cubic,
    back, bounce, elastic (2^x by shift and a quadratic); exactly 0 and 1 at the ends.
  - Timing: a step that takes time ends the frame; a following one that takes none
    (callbacks) runs in the same frame, as in Godot. A property step starts from the value the
    property has then. `tweens::update()` runs after `process()`, before `propagate()`.
  - Lifetime: pools of `DL_TWEENS` (32) and `DL_TWEEN_STEPS` (128); `Node::tweenRefs_` counts
    owned tweens and steps aimed at the node, so `exitTree` (owner: stop) and `~Node` (target:
    drop its steps) only search the pools when it's non-zero.
  - Catcher: the game-over dim is a `tweenMethod`, in parallel with the lines dropping in with a
    bounce. DS and PC screenshots.
  - 204 PC tests.
- **Built in 8e:**
  - Input actions (`core/input/input.h`): `input::pressed("jump")` / `held` / `released`; the
    argument is an `Action` with a `consteval` constructor, so the name is hashed while compiling
    (`Action::named(text)` for run-time names). Held while any of its buttons is down, pressed
    when the first goes down. Built in: `ui_accept` (A, Start), `ui_cancel` (B), `ui_up/down/
    left/right`. A table of `DL_INPUT_ACTIONS` (32), `constinit`, so the game's registrations
    (constructors of globals) find the built-ins there; `input::bind` adds or remaps; an unknown
    name panics with the name.
  - `input.json` (optional, beside the Makefile; `INPUTFILE`): dlscene's `--input-out` writes
    `build/input.cpp` (DS) and `build/pc/input.cpp`, one `input::ActionRegistration` per action;
    every mistake reported with the file and action (`duality/asset_pipeline/project/input_converter.*`).
  - `Control : Node2D` (`nodes/gui/control.*`): `size` (centred on the position, like an Area2D's
    rect), `focusMode` (None, Touch, All), `autofocus`; `focusEntered`, `focusExited`,
    `touched`; `grabFocus`, `releaseFocus`, `hasFocus`. A child named `Focus` is shown only while
    focused. `Button : Control` (`nodes/gui/button.*`): `disabled`, `focusSound`, `pressSound`,
    `pressed`, `press()`.
  - The GUI pass, `GuiInput` (`nodes/tree/gui_input.*`, `tree.gui()`): the app loop runs it after
    `input::update`, before `process()`, so `pressed` arrives in the frame of the input. It keeps
    no list: a tap or a d-pad press walks the tree (pre-order = draw order, so the last hit is
    the topmost). D-pad: the least `ahead + 2 * |sideways|` between box centres with `ahead > 0`.
    Lifting the stylus presses the tapped button only if still inside. Autofocus applies at the
    next pass (signals connected by then); hidden controls lose the focus; leaving the tree drops
    it silently; muted input (a transition's "out") reaches no control.
  - Catcher starts in a title scene (`title.scene.json`, `Title` in `source/menus.cpp`): the logo
    drops in with a bounce, an apple bobs (a looping tween), Play / Credits buttons flanked by
    apples while focused; Play irises into the game on the button, Credits wipes to the credits
    (`credits.scene.json`: music, sounds, font), Back or B wipes back. In the game, B at game over
    fades to the title; its controls are actions from `input.json`. Checked with a scripted input
    sequence on DS (melonDS) and PC.
  - 218 PC tests.
- **Steps:** 8a effects + `screen::`; 8b transitions (fade, mosaic); 8c iris and wipe (HBlank
  DMA; settle the GBATEK gaps in melonDS); 8d tweens; 8e input actions, `Control` and `Button`,
  Catcher's title and credits.

## Phase 9: save data

> Designed 2026-11-25 (the user targets the DSi with its own SD slot); walkthrough with an encoder,
> version rules and a power-cut simulation: [docs/learning/save-data.html](learning/save-data.html).

- **Files on the SD card** through BlocksDS's FAT (`fatInitDefault()`): on a DSi (the target; the
  ROM header is "DS or DSi") the console's slot, `sd:/`; on a DS a flashcart's card through DLDI,
  `fat:/`; the engine uses `fatGetDefaultDrive()`. No cartridge EEPROM, no NitroFS (read-only).
  PC host: `SDL_GetPrefPath("duality", NAME)`, or `DUALITY_SAVE_DIR`.
- **Location:** `<drive>/data/<NAME>/<slot>.sav` (survives moving or updating the ROM).
- **A save is a plain struct**, `DL_SAVE(Progress, best, ...)` in its header, a global; fields of
  int, bool, fx12, Vector2, Color, enums, `char[N]`, fixed integer arrays. `save::load(progress,
  slot)` / `save::store(...)` return a `save::Result`; `save::available()`. At most
  `DL_SAVE_BYTES` (4 KB), a static buffer.
- **Format:** header ("DLSV", version, record count, struct type id, payload size, CRC-32), then
  records `{u32 fieldId; u8 type; u16 size; value}` with the scene format's value encoding.
  Loading matches by id: unknown records skipped, missing fields keep defaults, a changed type
  skipped, arrays and strings copy what fits. No migration code.
- **Never half-written:** write `save.tmp`, rename `save.sav` -> `save.bak`, `save.tmp` ->
  `save.sav`, remove the backup; loading takes the first of `.sav`, `.tmp`, `.bak` with a good
  checksum (a complete `.tmp` is newer than the backup). Renames never replace (FAT's rule; the
  PC's `std::rename` on Windows too): the stale backup is removed first.
- **No storage** (melonDS without an SD card, a removed card): the game runs, data stays in RAM,
  `available()` is false; the game decides what to tell the player. Never a panic.
- **Storing blocks**; games store at quiet moments (game over, menus, a transition's covered
  frame). Mounting (~20 KB cache) on the first save call.
- **Layer:** a new top-level `save/`, beside `render/` and `audio/` (uses platform and core, knows
  no nodes); the platform gains file calls relative to the game's save folder. CRC-32 in
  `core/hash.h`.
- **Steps:** 9a the format, `DL_SAVE`, CRC-32, the write and recovery sequence, the PC backend,
  with tests; 9b the DS backend, the no-storage path, Catcher's best score and games played on its
  title screen (PC, melonDS, a DSi), a store's duration measured.
- **Built in 9a:**
  - `save/save.h|.cpp`: `DL_SAVE(Struct, members...)` (an inline `dlSaveType(const Struct *)`
    found by ADL; `DL_FOR_EACH` in `core/preprocessor.h` applies a macro per member) and
    `DL_SAVE_AS` for a renamed struct; compile-time checks of types, duplicates and size.
    Integers and enums up to 32 bits, bool, fx12, Vector2, Color, `char[N]`, integer arrays.
    `save::load` / `store` / `erase` / `available`, `save::Result`; `encode` / `decode` (decode
    validates everything before changing the struct).
  - CRC-32 (`core::crc32`, table computed at compile time) over the header and the records.
  - Platform calls `storageAvailable`, `readFile`, `writeFile`, `renameFile`, `removeFile`: PC
    backend `platform/pc/storage.cpp` (SDL's preference folder, `DUALITY_SAVE_DIR`); DS stub
    (unavailable) until 9b; the tests' in-memory card can cut the power after any change.
  - Catcher: `Progress {best, games}` (`source/progress.h`), loaded once by the title (shown there),
    stored at each game over. In the PC host a game over wrote a 42-byte `save.sav`, and the next
    start showed "Best 1   Games 1".
  - 227 PC tests.
- **Built in 9b:**
  - `platform/nds/storage.cpp`: `fatInitDefault()` on the first call, `fatGetDefaultDrive()`
    ("sd:/" on a DSi, "fat:/" through DLDI on a DS), folders `data/` and `data/NAME/` created
    (`DL_GAME_NAME` now passed to the DS build too); C file calls for the rest.
  - In melonDS (DS mode, DLDI image): the first start loads `Missing`; a game over stores in
    2.5 ms; the next start loads `Loaded`. Without DLDI (melonDS's default) the load is
    `Unavailable` and Catcher's title says "(no SD card: scores aren't saved)".
  - Still to check on the DSi: `sd:/`, a real card's timing, music during a store.
  - DSi power button (found by the user on hardware): "Using TLS from IRQ" crash. libnds 1.25
    calls `exit(0)` inside the FIFO interrupt when the ARM7 asks for a reset; with the DSi's SD
    mounted, exit's clean-up waits on the ARM7 and touches thread-local data, which libnds
    forbids in interrupts (not reproducible in melonDS's DS mode: DLDI runs on the ARM9).
    Workaround: after mounting, `atexit(_exit)` (newest handler first) ends at once; stores
    close their files, so nothing is lost. libnds master (Nov 2026) runs FIFO messages on a
    thread; remove the workaround when a BlocksDS release has it.
- **Built 2026-12-05: card files and image textures** (for the owner's home-screen launcher, a private
  project that reads ROM banners):
  - `save/card.h`: `card::read(path, offset, out, capacity)` and `card::listFolder(path, each)`,
    read only, paths from the card's root so one path works on `sd:/` and `fat:/`. Platform calls
    `readCardFile` / `listCardFolder` (a function pointer and a context; the template wraps a lambda,
    no heap). DS: the drive the save storage mounts, `opendir` / `readdir`. PC host: the folder
    `DUALITY_CARD_DIR` names (`--card DIR` sets it), wide paths on Windows; none: the calls fail and
    the host says so once. Writing anywhere on the card is left out until a game needs it.
- **Built 2026-12-05: writing card files, starting programs** (the launcher's L3: it hands launches to
  TWiLight Menu++ by editing its settings.ini and starting its `main.srldr`):
  - `card::write(path, data, size)`: the whole file to `<path>.new`, then remove + rename (FAT's
    rename won't replace), so a failed write leaves the old file. `card::root()`: `"sd:/"` / `"fat:/"`
    for paths handed to other programs (PC host `"sd:/"`). Platform: `writeCardFile`, `cardRoot`.
  - `os::startProgram(path)` (`platform::startProgram`; DS in `nds/programs.cpp`): points the loader
    TWiLight left in RAM at the file and quits into it, dlrun's mechanism (`remote/resident_loader.*`,
    now built with `DL_LINK` or `DL_START_PROGRAMS`). Opt-in, `START_PROGRAMS := 1` in a game's
    Makefile, because the loader must be copied at start-up (`platform::init`; a 40 KB array). The
    whole data cache is written back before the jump, so RAM a program leaves for the next one
    (TWiLight's flags at 0x02000000) arrives. The loader stays pointed at the program: one that just
    quits restarts, unless it re-points the loader (TWiLight's programs install a fresh one). PC host:
    prints the path and quits.
  - **2026-12-12: `os::rebootInto(path)`**, for programs that fail after another has run: on the
    owner's DSi, nds-bootstrap hangs before its log after any modern-libnds homebrew (ours, or
    devkitPro's hello world) ran, even started from TWiLight's own menu; only a reset clears the
    state left behind (launcher SPEC L3a). It fills Unlaunch's autoload block
    (`platform/unlaunch_autoload.h`, plain C++ and tested, with the BIOS CRC-16) at 0x02000800,
    writes the cache back and asks the stock ARM7 for `systemReboot()` (power-management chip:
    warm boot, then reset). Main RAM survives, so flags left at 0x02000000 arrive. Checks in
    `os.cpp` (SD card, file exists); the DS side also compares the CRC with `swiCRC16`. DS,
    flashcart: a reason back. PC host: prints and quits.
  - **2026-12-12: `os::startSystemSettings(region)`, `os::readWirelessOn` / `os::setWirelessOn`**,
    for the DSi's own controls. Both need the power-management chip (I2C_PM, the DSi's MCU), which
    BlocksDS' prebuilt ARM7 program can't reach (its I2C commands address the cameras). Opt-in,
    `DSI_SYSTEM := 1`: the build then links duality's own ARM7 program, BlocksDS v2.0.1's default core
    (`third_party/blocksds_arm7/`) plus one FIFO handler (`platform/nds/arm7/dsi_system_arm7.c`,
    `FIFO_USER_08`), with dswifi in debug builds. Wi-Fi: MCU 0x30 (0x13 / 0x12) and SCFG_WL bit 0;
    System Settings: the DSi menu's warm-boot block "CNLT" at 0x02000300
    (`platform/dsi_launcher_param.h`, tested), then MCU 0x12 |= 1, 0x70 = 1, 0x11 = 1. Both as
    TWiLight Menu++ does them. Other builds get a reason back. PC host: a Wi-Fi flag; System
    Settings prints and quits.
  - `render/textures/image_texture.h`: `ImageTexture` / `ImageTextureOf<W, H>`, a 4bpp one-frame sprite
    texture whose tiles and 16 colours the game sets (Godot's ImageTexture; storage in the object,
    like `CanvasTextureOf`). `Texture::image` gives it an exclusive palette slot
    (`sprite_palettes::acquireExclusive`), so `set()` -> `Texture::imageChanged()` rewrites its
    tiles in place (`writeSpriteBlocks`) and refreshes its slot; a shared slot would change
    other textures' colours. Limit: a node tinted through `palette_tints` keeps the colours it copied.
    `Texture::isLegalSize` is now `constexpr` (checked at compile time by `ImageTextureOf`).
  - 7 tests (`tests/save/test_card.cpp`, `tests/render/test_image_texture.cpp`); the tests' fake
    card is `host_platform::card()`.

## Phase 10: on-screen keyboard

> Designed 2026-11-25 (the user asked why not libnds's: ours costs the same, one background image,
> and fits the engine's layers, the PC host and the GUI); walkthrough with a working keyboard and the
> requirements for custom art: [docs/learning/keyboard.html](learning/keyboard.html).

- **One image** on an image layer of the bottom screen; keys on the 8x8 grid, so border pieces are
  shared tiles; pages are maps; the highlighted key's cells use a second, brighter extended
  palette. A tap is a cell lookup.
- **Default generated at run time** (`render/text/keyboard_art.*`): a layout table (43 keys, 3 pages),
  a font, three colours. `plan` counts the tiles from glyph boxes (labels repeated across pages
  share tiles: 240 for the default); `draw` makes them a key at a time into the image tile pool
  (`platform::uploadImageTiles(screen, nullptr, n)` reserves, `writeImageTiles` fills).
- **`Keyboard : Control`** (`nodes/gui/keyboard.*`): text, `maxLength`, an optional Label, colours,
  `clickSound`; `textChanged`, `submitted`, `cancelled`. Taps (on release, same key), d-pad
  between keys (the GUI's rule; past the edge the focus leaves), A types, B deletes / cancels,
  Start submits, L is Shift (one capital, caps lock, off). New `Control` hooks for it:
  `engineTouchPressed(at)`, `engineTouchReleased(at, inside)`, `engineNavigate(direction)`.
- **Renderer:** a Keyboard on an image layer (its scene's engine: the touch screen) wins over Background2Ds there; its
  cells are hardware entries already (`fillCells`).
- **Built in 10a:** all of the above; Catcher's title has a Name button opening
  `name.scene.json` (the name is saved with the best score: "Best 5 by PLAYER"). Checked on DS
  (melonDS) and PC with scripted input. Generation measured in melonDS: 44 ms at first, 9 ms
  after drawing each key once into a buffer, counting text cells from glyph boxes, hashing
  labels, and keeping the tile buffer in main RAM. Found on the way: the DS's `copyToVram` used
  DMA from the stack, which is in DTCM, where DMA can't read (tiles came out blank; the PC was
  fine): it now copies such sources with the CPU. 236 PC tests.
- **Steps:** 10a done; 10b custom art (Aseprite: tags for pages, slices for keys; converter checks),
  typing with the PC's keyboard.

## Phase 11: the console (clock, settings, lid, log)

> Designed and built 2026-11-25: the cheap "next" rows of the feature catalogue.

- **`os::`** (`platform/os.h`; portable part `platform/os.cpp`, then one `os.cpp` per
  platform): `now()` (date, time, weekday: the DS's real-time clock, which keeps no time
  zone; PC: SDL's local time), `userName()`, `language()`, `favouriteColor()` (the 16
  theme colours of the DS settings), `birthday()`. The settings are read once by
  `os::init()` in `app::run`, after `platform::init`. On the DS, the ARM7 copies the
  firmware's settings a frame or two after start, so `readSettings` waits (at most 10
  frames) for the version byte. Names are UTF-16 on the DS and UTF-8 on the PC. Both are
  turned into Latin-1, the fonts' one byte per character (ASCII only until F9, when accents were
  dropped), and any other character makes the name `""`, so the game falls back to its own. The
  PC host reads `DUALITY_USER_NAME`, then `USERNAME` / `USER`, with `SDL_getenv`.
  Windows' `getenv` gives the ANSI code page, not UTF-8.
- **The lid: the engine owns sleep.** libnds's ARM7 sleeps on its own a few frames after
  the lid closes, whatever the ARM9 is doing; that could be in the middle of a save, and
  the game is never told. So `platform::init` calls `disableSleep()`. The app loop then
  handles the lid:
  - on the frame the lid closes, `SceneTree::notifyLid` calls `onPaused()` on every
    node, parents first, before the GUI pass;
  - that frame runs to the end;
  - unless `os::setSleepOnLid(false)`, `platform::sleepUntilLidOpens()` runs between
    frames: on the DS, `systemSleep()` and then a wait for the lid to read open;
  - on the next frame, `onResumed()` runs.

  A save happens inside a frame and sleep only between frames, so a save is never cut.
  The ARM9's `systemSleep()` goes straight to the ARM7's sleep handler, which doesn't
  check `disableSleep` (checked in the libnds 1.25 disassembly). The input layer knows
  the lid too: `input::lidClosed()`, `lidJustClosed()` and `lidJustOpened()`, which a
  transition's mute doesn't hide. PC host: F3 is the lid; both screens go black, the
  sound pauses, and nothing runs until F3 again.
- **`debug::log(fmt, ...)`** (`core/debug.h`): one line to stderr. On the DS,
  `consoleDebugInit(DebugDevice_NOCASH)` sends stderr to the no$gba debug port. melonDS
  prints it in its log, which `run` shows in the terminal it was started from.
- **Catcher:** the record's default name is the console owner's (when there's no save
  and the name converts). The save result is logged with `debug::log`.
- **Checked:** 242 PC tests. In the PC host: F3 closes and opens the lid; `DUALITY_USER_NAME`
  "Hélène" comes out as "Helene". In melonDS: `debug::log` appears in its log, and the
  firmware name ("melonDS") is read. **Not yet checked: sleep on a real DSi** (close the
  lid mid-game; the game should resume where it was).

## Phase 12: physics bodies

> Designed and built 2026-11-25. The user asked whether this needs a physics engine (own or
> vendored) and a Godot-like server with RIDs. Decided: no engine. Write our own kinematic
> bodies on top of the existing collision code, with no `RigidBody2D`, in fixed point. Rename
> `CollisionWorld` to `PhysicsServer` (the user's choice of name), with no RID layer. The test
> game is a brick-breaker. Walkthrough with an interactive sweep: [docs/learning/physics.html](learning/physics.html).

- **Why no vendored engine.** Box2D and Chipmunk use floats; the DS has no FPU, and our PC tests
  only predict the DS bit for bit in fixed point. Their core, a constraint solver (stacking,
  joints), is what we wouldn't use. Platformers, top-down games and brick-breakers need only
  static and kinematic bodies.
- **One primitive** (`core/math/point_cast.*` and `core/math/convex_polygon.*`): `castPoint(from, motion, RoundedBox, hit)`, a point
  moving against an axis-aligned box grown by a radius. Moving shape A against shape B is A's
  centre against B grown by A (the Minkowski sum), and for circles and axis-aligned rectangles
  that is always a rounded box. The method:
  - slabs for the outer box, with times as exact 64-bit fractions;
  - then either a flat face, or a corner square where it solves a quadratic against the quarter
    circle, at 1/64 px in 64-bit, using the hardware square root;
  - starting inside or on the surface, it blocks only a motion that goes further in, which is
    what lets bodies slide and leave surfaces.

  Limits (asserted): a motion under 512 px, a radius under 256 px.
- **`PhysicsServer`** (`nodes/tree/physics_server.*`, `SceneTree::physics()`): the old overlap
  pass, plus queries:
  - `raycast(RayQuery)`: bodies, and areas if asked; a mask; an object to exclude;
    `hitFromInside`;
  - `castShape(shape, kind, motion, mask, exclude)`.

  Each query visits every object, with a bounding-box reject first. Queries see objects where
  the last pass left them, except bodies moved since by `moveAndCollide`, whose server shape is
  updated at once. `step()` counts passes.
- **Bodies** (`nodes/2d/physics/physics_body2d.*`):
  - `PhysicsBody2D` has mask 1 by default, as in Godot, and
    `moveAndCollide(motion, testOnly) -> KinematicCollision2D` (collider, position, normal,
    travel, remainder).
  - `StaticBody2D`.
  - `CharacterBody2D` has `velocity` (pixels per frame), `upDirection`, `floorMaxAngle` (45°)
    and `moveAndSlide()`, which makes at most 4 moves and slides velocity and remainder along
    each surface. It reports `isOnFloor` / `isOnWall` / `isOnCeiling`, `floorNormal` and its
    slide collisions.
  - `Vector2::bounce(n)` / `slide(n)`, as in Godot.

  Only bodies block a body; areas report bodies (`Area2D::bodyEntered` / `bodyExited`).
  Moving bodies count as fixed while another one moves; there is no pushing. A body's
  position is changed at once by a move, and its `globalTransform()` follows at propagate
  (decision D3). The current position is `parentTransform() * position`, with
  `Node2D::parentTransform()` added for this.
- **`RayCast2D`** (`nodes/2d/physics/ray_cast2d.*`): `targetPosition` in its own space, `mask`,
  `enabled`, `collideWithBodies` / `collideWithAreas`, `hitFromInside` and `excludeParent`.
  Its answer is computed when first asked in a frame and kept for the rest of it;
  `forceRaycastUpdate()` recomputes it now.
- **Bricks** (`examples/bricks`): walls and 70 bricks as static bodies; the paddle a
  character body moved with `moveAndCollide`; the ball a character body bouncing, with the
  angle off the paddle depending on where it lands. A `RayCast2D` shows the aim as dots. The
  field spans both screens.
- **Checked:** 257 PC tests (15 new: hand-worked sweeps, sliding, a ball bouncing in a box for
  600 frames without escaping, raycasts, area body signals). Bricks played in the PC host:
  launch, brick hit, lost ball. In melonDS the aim ray ends on the brick, at 60 fps.
- **World boundaries** (asked for after 12 was built): `CollisionShape::WorldBoundary`, Godot's
  `WorldBoundaryShape2D`. It is the infinite line through the node, with its normal being the
  node's up turned by its global rotation (the one shape rotation affects). A half-plane test
  is `gap = n·(c − p) − extent`, swept by `castPointHalfPlane`. Two boundaries never collide, and a
  boundary can't be moved. Slopes under 45° are floors. 261 tests.
- **Later:** pushing. (Rotated rectangles, tile-map collision and stopping on slopes came in 13d.)

## Phase 13: tile maps, cameras, draw order (design)

> Designed 2026-11-25, the last engine phase before the editor (phase 3). Agreed with the
> user: Tiled as the map editor (closest to Godot's TileSet: per-tile collision, properties,
> animation; LDtk was the alternative); two tile layers per screen, with sprites between
> them; cameras over one screen or both. Walkthrough: [docs/learning/tilemaps.html](learning/tilemaps.html).

- **Hardware layers after this phase:**
  - BG0 debug text and BG1 Labels, both at priority 0;
  - BG2 the front world layer (priority 1) and BG3 the back world layer (priority 2), each a
    TileMapLayer, a Background2D or the Keyboard;
  - sprites at priority 1, 2 or 3, from their z.

  A sprite can be in front of both world layers, between them or behind both, which is the
  classic way to walk behind a treetop.
- **Draw order:** `Sprite2D.z` becomes `zIndex` on every `Node2D`, relative to the parent by
  default; tile layers have a z too. `ySortEnabled` draws a node's children by y, using
  `ySortOrigin` as each child's feet. Y-sort works between sprites; single tiles can't be
  interleaved with sprites, so such things are sprites placed from the map's objects.
- **`Camera2D`:** `screens` is Both (one tall window with the gap), Top or Bottom; a screen
  without a camera keeps today's fixed layout. It follows its parent, with `limit`s,
  smoothing, drag margins and an `offset` for shake. There is no zoom.
- **`CanvasLayer`:** its children are in screen space; on a screen with a camera, Labels must
  be in one, because the text layer scrolls as a whole. **`Parallax2D`** scrolls its children
  at `scrollScale` times the camera's speed.
- **Tiled maps become scenes:** `maps/*.tmj` (tile sets as `.tsj` or embedded) are converted
  at build time to a Node2D root with a `TileMapLayer` per tile layer and a scene instance per
  object (the object's class names the scene). Tile sets become 8x8 8bpp hardware tiles,
  deduplicated, sharing the image pool. Flips are free; animated tiles rewrite one tile's
  VRAM per animation frame. Custom properties can be queried (`tileAt`, `tileData`,
  `localToMap`). Large maps scroll through a ring in the 64x64 hardware map (F8a, below), and
  layers past 64 cells are read from the card by chunks (F8b, below). Autotiling (terrain
  painting) stays in the editor: Tiled now, ours later.
- **Tile collision:** a `TileMapLayer` is one physics object, queried by walking the grid
  cells along a motion. The sweep primitive generalises to a **convex polygon grown by a
  radius**, which covers slopes (45° and 22.5°), half tiles and rotated rectangles. `oneWay`
  works on any collision object. `CharacterBody2D.floorStopOnSlope` is added.
- **Steps:** 13a z / y-sort; 13b cameras, CanvasLayer, parallax; 13c the Tiled converter and
  TileMapLayer drawing; 13d polygon sweeps, tile collision, one-way, stop on slope; 13e a
  platformer with CC0 tiles.
- **Built 13a (2026-11-26):**
  - `Node2D` has `zIndex`, `zAsRelative`, `ySortEnabled` and `ySortOrigin`, replacing
    `Sprite2D.z` (scene files say `zIndex`).
  - The renderer adds z up through the tree, and walks a y-sorted node's children in y
    order (a stable sort, in a slice of a fixed buffer, nestable).
  - `OamEntry::priority`: image layers are now at priorities 1 and 2. A sprite gets 1, 2 or 3
    from its z against the z of what each layer shows; ties put the sprite in front; behind
    the back layer is behind both.
  - Sprite-to-sprite order on the hardware goes by OAM index whatever the priority. The sort
    puts front priorities first (priority is monotonic in z), so the PC's software renderer
    draws each priority's sprites at that level and gets the same picture.
- **Built 13b:**
  - `Camera2D` (`nodes/2d/canvas/camera2d.*`) registers with the `SceneTree`.
    `SceneTree::updateCameras(layout)` runs after propagate, so the view follows this
    frame's positions. The order is drag margins, smoothing (a fraction per frame), offset,
    limits (64-bit, so ±100000 defaults work), then whole pixels.
  - With Both, the target is at the top screen's middle. The first screenshot showed the
    window's middle is the gap, which hides the target.
  - `cameraFor(screen)`: the last registered enabled camera that covers the screen.
  - The renderer gives each sprite and layer a scroll factor: 1, or 0 under a
    `CanvasLayer`, or a `Parallax2D`'s `scrollScale` (multiplied when nested). It shifts
    them by the camera's scroll times that factor.
  - Labels never scroll. F2 shapes follow the camera.
  - The gallery's `camera` scene: the D-pad walks over the 1200x700 image; Start switches
    between Both and Top. It has parallax enemies, a fixed crosshair, and pillars on the front
    layer at z 5 that the walker (z 1) passes behind. Checked on DS (melonDS) and PC.
  - 270 PC tests.
- **Built 13c, parts 1-2:**
  - `render/2d/tile_set.*`, `render/2d/tile_map_data.*`: `TileSet` (a background texture of square tiles, 8/16/32 px; a tile
    is a block of its cells) and `TileMapData` (cells as `tile_cell`: tile + 1, flip x/y bits
    14/15), both found by name. A new property type `TileMap` names one in scenes.
  - `TileMapLayer` (`nodes/2d/canvas/tile_map_layer.*`): an image layer like Background2D (the
    later in the tree wins the layer); its window is filled cell by cell, with flipped tiles
    reversing their cells' order and flipping each. Queries: `localToMap`, `mapToLocal`,
    `worldToMap`, `cellTile` / flips.
  - `tools/map_converter.*`: `maps/*.tmj` (directly in the folder: a map is a scene, named
    like an identifier) with embedded or external `.tsj` tile sets (PNG or Aseprite image;
    `bakeArt(..., asBackground)`).
    - Tile layers, bottom to top, become Back then Front; Tiled layer properties `zIndex`
      and `screens` are read.
    - The converter refuses rotated tiles, infinite maps, more than two tile layers, several
      tile sets in one layer, non-CSV data, and tiles that aren't square 8/16/32 px.
  - dlscene `--maps-out` writes `build/maps.cpp`: the tile set images, TileSets,
    TileMapData, and each map's scene (DL_SCENE). Both DS and PC compile it in; the PC
    doesn't reload maps yet. `--out` with `--map-root` lets START_SCENE and properties
    name maps and their layers.
  - `examples/platformer`: `maps/level1.tmj` (64x24 tiles of 16 px, with a script-drawn tile
    set) under a walker with a camera. Checked on DS (melonDS) and PC. 278 PC tests.
- **Built 13c, part 3:**
  - **Scene instances** (docs/learning/scenes.html, section 8): a node with `"instance": "coin"` (and
    `props` for its root, `overrides` by path for its other nodes) is replaced by that scene's
    nodes in the converter; the binary format and the loader don't change. The first node may
    be an instance (an inherited scene); cycles are errors. `convertScene` takes a
    `SceneSource` (name -> JSON); dlscene and the PC host supply the scene files and the maps.
    Decided: copy, not reference (the loader's one checked pass and known memory stay; ROM
    pays a few dozen bytes per instanced node).
  - **Map scenes move to the scene run**: `maps.cpp` holds the tile sets and tile data only;
    `scenes.cpp` holds every scene, maps' included (`mapScenes()`: a map's scene without
    baking its images). The PC host converts maps' scenes from the `.tmj` files like scene
    files (objects reload live; tiles need a rebuild), and converts every scene again after
    any change (a scene may contain the changed one).
  - **Object layers**: a `Node2D` per layer (its `zIndex` property kept), a node per object:
    a class naming a scene is an instance, one naming a node type that node, none a `Node2D`
    marker; at the point or the box's middle (tile objects included); properties as `props`
    (colour `#aarrggbb` -> `#rrggbb`, object -> a NodeRef path). Rotation is ignored (a warning).
  - **Tile animations**: `TileSet` keeps Tiled's animations (`TileAnimation`, frames rounded
    to 1/60 s). The renderer counts frames; `fillTiles` draws `shownTile(tile, frame)`, and a
    layer's key includes `lastAnimationChange(frame)` (when any animation last changed), so the
    window is rebuilt only then. The first design (rewriting a tile's VRAM) was dropped:
    deduplicated 8x8 tiles are shared between tiles.
  - **Tile custom data**: a `TileCustomDataLayer` per Tiled tile property (int, bool,
    float as fx12, string), a value per tile. `TileMapLayer::cellTileData(cell)` gives a
    `TileData` (Godot's): `customInt` / `customBool` / `customFx12` / `customString`; an
    unknown layer or a wrong type panics.
  - Platformer: `world` instances `level1`, whose object layer places the `walker` scene
    (with the camera) and `coin` scenes (a `value` per coin from Tiled); the water animates;
    the HUD shows the `kind` of the tile under the walker. Checked on DS and PC. 283 PC tests.
- **Built 13d** (docs/learning/physics.html, section 9):
  - `core/math/point_cast`: convex polygons grown by a radius (1-8 points; circle, capsule,
    polygon): `orientPolygon`, `minkowskiSum` (edge merge), `castPointPolygon` (Cyrus-Beck
    clipping against the grown faces, corners as circles, exact fraction times; ties go to the
    face the motion runs into less), `polygonContains`. `CastHit::depth` (for one-way).
    Touching: a face met edge-on with no motion across it isn't entered (no catching on tile
    seams); a motion goes "into" a surface only beyond 1/512 px (the rounded 45-degree normal
    otherwise stopped slides dead).
  - Shapes: `Capsule` (radius, height), `Polygon` (`setPolygon`, or `"polygon": [[x, y], ...]` in scene files: a `PointList` property), rectangles turned
    by rotation (a 4-point outline); `oneWay` (blocks only onto the node's "up" side, from
    outside or within `ONE_WAY_MARGIN` = 1 px). `WorldShape` carries the world outline;
    `normal` became `up`. Overlaps of outlines: Minkowski sum + strict containment.
  - Tiles: `TileSetTables` (animations, custom data, collision shapes: `TileCollisionShape`,
    1/16 px, `box` fast path, `oneWay`); `TileMapLayer` `collisionEnabled` / `collisionLayer`,
    registered with the server (`addTileLayer`); queries test the cells under the swept
    bounding box (`cellRange`, `tileShapeInWorld`, flips applied). Hits carry `Node2D *collider`
    and `MapCell mapCell`. The converter reads Tiled's tile collision objects (rectangles,
    convex polygons, circles; `oneWay` on the object or its tile).
  - `CharacterBody2D`: `floorStopOnSlope` (straight-down velocity cancelled on floor),
    `floorSnapLength` (default 1 px); travel to a contact rounds towards zero (never ends inside).
  - PC F2 draws outlines and tile shapes.
  - Platformer: the walker is a `CharacterBody2D` (circle r 7, snap 4, run, variable jump),
    coins are `Area2D`s it collects; the level has 45-degree slopes (flipped going down) and
    one-way planks. Checked on DS and PC. 297 PC tests.
- **F7, rotated shapes checked (2026-12-18; docs/game-features-plan.md):** nothing new was needed in
  the engine. Two tests: a body walking up a rotated rectangle (not a tile slope), and a bar turned
  every frame that blocks and reports overlaps from each pass's new outline. The platformer has a
  ramp (a rectangle tilted 22.6 degrees) and a spinning bar (an `Area2D` that sends the walker back)
  at its far end. Cost in melonDS: a circle cast against a rotated rectangle adds 4.2 us per pair
  (best of 8 x 64 casts, ramp on its layer minus off). A whole test cast from the walker costs
  65 us even when no shape is near, which is worth a look before scenes with many bodies. The
  ramp and spinner on screen: 0 dropped frames. Found: a turned hardware sprite shows only inside
  its doubled box, so long thin art is cut off; the example draws it in square textures, and
  Sprite2D's doc says so. Bodies still never push each other, so a spinning bar can't carry or
  shove a body; it is a hazard (an area), not a platform.
- **F8a, the hardware map as a ring (2026-12-19; docs/game-features-plan.md):** maps of any size
  already scrolled, but each cell the camera crossed refilled the whole 33x25-cell window and copied
  25 rows. Now an unturned image layer (TileMapLayer, Background2D, Keyboard) keeps image cell (c, r)
  at map cell (c & 63, r & 63) with wrapping on, and its reference point is the screen's corner in the
  image, modulo 512. A cell step blanks the column or row leaving the window and fills the one
  entering it, so outside the window stays blank (a WaveEffect still shows backdrop past it). A jump
  of more than 8 cells (`RING_STEP_MAX`), or another picture, refills the window. Turned, scaled,
  repeated or effect-placed layers keep the window at the map's corner. The state says what
  changed since which version (`changedRows`, `changedCols`, `changedSince`); `imageMapCopy` turns
  that into rows to copy by DMA and columns by the CPU, or every row if the platform missed a
  version. Showcase `roam` (2048x2048, replay `roam_all_ways.txt`, a step every 1.5 frames) in
  melonDS: refill 133 us and copy 64 us on average, against 2572 us and 160 us for the whole window;
  0 dropped frames; no torn row. Worst cases (about 1.3 ms for both) were the same in either build:
  outside time (the music's interrupt) landing in the timed span. Test: a 1600x1280 map scrolled
  along a path, VRAM rebuilt only through `imageMapCopy`, equal to the map and to a fresh renderer's.
- **F8b, large maps from the card (2026-12-19):** a map layer wider or taller than 64 cells
  (`STREAM_CELLS`) isn't compiled in: the map run writes it to the ROM file `maps/chunks.bin`, in
  chunks of 32x32 cells (2 KB, row of chunks by row, edges padded empty), and its TileMapData holds
  the file offset and a byte per chunk (the cache slot + 1). `maps/NAME.import.json`
  `{ "stream": false }` keeps a map's layers compiled in; `true` streams small ones. One
  `MapChunkCache` (`render/2d/map_chunk_cache.h`) serves every streamed layer: `DL_MAP_CHUNKS`
  slots (default 32, 64 KB; project.json `"limits": { "mapChunks": N }`, the editor's Engine
  limits), the chunk used longest ago dropped when full. `TileMapData::cell` stays the only way
  in, so collision, navigation and code read the full map unchanged. Before it fills a window the
  renderer loads the chunks under it at once and those within 64 px around it (`MAP_PREFETCH_CELLS`),
  at most 2 of those a frame; a read of a chunk not loaded (collision or code far from the camera,
  a NavigationRegion2D's bake of the whole map) loads it at once, a stall the resource monitor
  counts ("Map chunk stalls", beside "Map chunks"). The file stays open after its first read (one
  of the `ROM_FILES` handles). The editor converts maps in memory and never streams; its asset
  inspector says which layers the DS reads from the card. Tests: the converter's chunk layout and
  import setting, cells read through the cache equal to the compiled map, the oldest chunk dropped,
  and a streamed map scrolled and jumped giving the same window as the compiled one with no stall.
  Showcase `roam` (128x128 tiles, 16 chunks, streamed by size) with replay `roam_all_ways.txt` in
  melonDS: 11 chunks read, about 0.6 ms each (1.25 ms for the first, which opens the file), 0
  stalls, 0 dropped frames. Two margin reads in one frame cost about 1.2 ms; still to measure on
  a DSi, whose game is read from the SD card.
- **Files split by class** (after 13d): `nodes/2d/physics/area2d.*` -> `collision_object2d.*` (the base,
  shapes) + `area2d.*`; `camera2d.*` -> `camera2d.*`, `canvas_layer.*`, `parallax2d.*`;
  `physics_body2d.*` -> `physics_body2d.*` (base, `KinematicCollision2D`), `static_body2d.*`,
  `character_body2d.*`; `render/tile_map.*` -> `tile_set.*` + `tile_map_data.*`;
  `core/math/sweep.*` -> `point_cast.*` (`castPoint`, `castPointPolygon`, `castPointHalfPlane`,
  `CastHit`: where a moving point first touches a shape) + `convex_polygon.*` (orientation,
  Minkowski sums, containment, grown faces). Rule: a file holds one class (or one module whose
  types belong together), named for what it holds.

## Phase 14: the compositor (2026-11-28)

> Walkthrough with a line-program simulation: [docs/learning/compositor.html](learning/compositor.html). Showcase:
> `examples/showcase` (Hinge).

- **Rotation layers.** Display mode 5: BG2 and BG3 are extended rotation layers (512x512 maps,
  64x64 entries, the same 8bpp tiles, extended palettes and entries; new VRAM layout in
  `platform/nds/platform.cpp`). An image layer's placement is a matrix and a reference point
  (`ImagePlacement`); the renderer builds the window of cells the (turned) screen sees.
- **The line table.** Per screen, one `LineState` per line, laid out as the registers from
  0x04000014 (BG1 scroll, BG2/BG3 placement, WIN0H/WIN1H; 48 bytes), copied by one HBlank DMA
  per screen (channels 0 and 1) when anything changes from line to line; otherwise the registers
  once. `Renderer::composeLines` builds it last: the renderer's placement, the game's windows,
  the line programs in tree order, then a transition's mask (which takes the windows).
- **Windows.** `ScreenWindow` (Rect, Ellipse: windows 0 and 1; Sprites: the object window, from
  sprites with `asWindow`), each with its region's rule (layers shown, effects on); the first
  sets "outside". Three per screen; extras counted ("Windows left out").
- **Line programs.** `LineEffect` (a game derives its own: `line(engine, y, state) const`),
  `WaveEffect`, `PerspectiveEffect` (owns its layer: the image loaded whole, repeated and
  wrapping with `repeat`).
- **The echo.** Display capture blended with the last capture into bank A, shown in display
  mode 2; the main engine's sprites move to bank E (64 KB) while it's on. `ScreenEnvironment`'s
  `echo` (it replaced `EchoEffect`). Main engine only.
- **Fixed with it:** label tile uploads were dropped for one screen when two trees built in one
  frame (a one-screen scene on each screen): each tree now takes only its own screens' uploads.

## Phase 15: finishing 2D (2026-11-28)

> The look of a node, a screen and a line, and a plan for the hardware's layers. Walkthroughs:
> [docs/learning/compositor.html](learning/compositor.html) (line effects), [docs/learning/screen-plan.html](learning/screen-plan.html).
> Showcase: `examples/showcase` (Paint, and the others moved to the new nodes).

- **The principle.** A look is set on a node (properties, inherited), on the screen (one
  `ScreenEnvironment` per screen), or per line (effects attached to what they change). A value the
  hardware has once per screen may still be a node's property: the frontmost's wins and the resource
  monitor counts the others. Every assignment comes from a plan a game can override, and every
  abstraction bottoms out in a reachable level (nodes, the screen plan, `LineState` / `DisplayState`
  raw and emulated on the PC, libnds).
- **`modulate` / `selfModulate`** (Node2D, Godot's): a `Color` with an alpha (scene format 4: Color is 3
  bytes), inherited. Its colour is a tinted copy of the node's palette (`render/2d/palette_tints.h`, 16 slots
  per kind per screen; a tint being tweened is tinted again in place); its alpha replaced `opacity`.
  No brightening past white on hardware sprites (15-bit colours have no headroom); overbright came with 3D-8 for quads. The DS's normal palettes are now copied in
  VBlank like the extended ones.
- **Translucency per sprite.** Sprites at another alpha than the screen's level become bitmap sprites
  (OAM mode 3, `render/2d/bitmap_sprites.h`: 2 bytes a pixel, tinted into the pixels, their own alpha;
  OAM mapping `SpriteMapping_Bmp_1D_128`). Labels may be translucent when all on the screen are.
- **`mosaic`** on Node2D, inherited as the largest: one size per screen for sprites, one for layers
  (`mosaicSizes`); a transition's screen-wide mosaic over it.
- **`ScreenEnvironment`**: brightness, fade (+ `fadeLabels`), tint over every palette (uploaded through it:
  sprite slots, copies, the shared palette, labels, bitmaps, the backdrop), mosaic, backdrop, echo. It
  replaced `EchoEffect` and the public `screen::` calls (engine-internal now).
- **Line effects attached to what they change**: `LayerEffect` (child of a Background2D, TileMapLayer or
  Label; `LayerLine`: placement and opacity), `ScreenEffect` (child of a ScreenEnvironment; `ScreenLine`:
  backdrop and fade), `RawLineEffect` (every register). Built in: `WaveEffect`, `PerspectiveEffect`
  (+ `fog`), `GradientEffect`. `LineEffect` is gone. The line table holds 0x10..0x57 (72 bytes; 13 words
  copied when only placement and window edges vary, 18 when rules, mosaic or blending do; BG0HOFS added
  2026-12-10 for the 3D picture: a LayerEffect under the current Camera3D moves it sideways) plus a backdrop
  per line (DMA channel 2, one screen at a time). It's built from the frame's registers, encoded by
  `display_state.h`'s functions the DS also uses; the PC emulator reads every register back per line.
- **Palette cycles**: an image's import settings, `"cycles": [{ "colors": [...], "fps": 8 }]` (named
  colours: palettes are sorted, so not index ranges); turned in the one palette upload path.
- **The screen plan** (`platform/screen_plan.h`, docs/learning/screen-plan.html): per screen, BG0 Off/Debug, BG1
  Off/Labels, BG2-BG3 Off/Image NAME/Bitmap NAME; `layoutVram` lays out the 128 KB; project.json's
  `"screenPlan"`, a scene's own (scene format 5: the plan in the header; the converter bakes the project's
  into scenes without one), or `setScreenPlan` mid-scene under a transition (`render/textures/screen_plan_change.h`:
  everything re-uploaded). Nodes name their `layer`; the editor edits plans (Project settings; the canvas
  toolbar's Scene button) and lists the layer names (`@screenLayer`).
- **Bitmaps**: Bitmap layers (8bpp, 256x256, the normal background palette). Art with more than 1023
  distinct tiles becomes a bitmap (at most 256x256, 224 colours); `CanvasTexture` is drawn at run time.
  All bitmaps share 224 colours, the entries text leaves free (`render/textures/bitmap_palette.h`), the same on both
  screens. Only changed rows are copied, in VBlank.
- **Not done:** 16-bit (direct colour) bitmaps (need more than a bank), the main engine's extra banks,
  maps larger than 512x512.
- **Deferred (decided 2026-11-28, to do later): more roles in the plan, the display mode derived from
  them.** Mode 5 stays the only mode until a role needs another; the plan, never the game, picks it.
  - *Image layers on BG0/BG1* (next of these): plain text layers holding 8bpp tiles with extended
    palettes (BGxCNT bit 13 puts BG0/BG1 in slots 2/3, shared with BG2/BG3), scrolling only, no
    turning or scaling; four parallax layers in mode 5. Work: `IMAGE_LAYERS` (2) is assumed in the
    renderer, DisplayState, the line table and the emulator; text maps of 512 wide are 32x32
    screen blocks (not rows); the ext palette slots shared per pair; per-line effects work on BG1
    but not on the debug text on BG0 (the line table's BG0HOFS serves only the 3D picture); the emulator draws text layers with
    extended palettes; layoutVram finds room for up to four 8 KB maps.
  - *Large bitmap* (mode 6, main engine only): one 512x1024 8bpp bitmap on BG2, banks A-D (512 KB):
    the bottom screen loses its layers and the top its sprite bank. For one-screen games.
  - *16-colour tiles* on BG2/BG3 (modes 0/1/3: text layers): half the VRAM per tile, but a second
    art pipeline (16-colour palettes per tile). Only when a game runs out of tile memory.
  - *3D on BG0*: with the 3D engine.
- **Fixed with it:** the PC build compiled its generated sources (art.cpp, ...) without `-MMD`, so a changed
  engine header didn't rebuild them (a stale `TextureData` layout crashed the host).

### The console: DS or DSi (2026-11-28)

- **project.json `"console"`**: `"DS"` (the default) or `"DSi"`; the editor's Project settings.
  - **DS**: the ROM runs on both (header unit code 2, BlocksDS's default). Sized for the DS: the
    linker refuses a program over 3.5 MB. On a DSi it runs in DSi mode, and `platform::init`
    sets the ARM9 to 134 MHz (headroom; the game is still timed on the DS, melonDS in DS mode).
  - **DSi**: DSi (and 3DS) only (`-uc 3`). Linked with BlocksDS's `dsi_arm9.specs` (15.5 MB of
    RAM for the program, its static memory and the heap). The generated data (scenes, art,
    sounds, maps) is compiled into `*.twl.cpp.o`, which the linker script puts in the DSi-only
    part of the ROM (the "arm9i" binary, loaded at 0x02400000): the main binary a DSi loads is
    limited to about 2.75 MB, the DSi part isn't. `DL_CONSOLE_DSI` is defined; game objects go
    in `build/game-dsi/` (compiled with it). Started on a DS (a flashcart can), a constructor of
    priority 101 panics before anything touches the missing data.
- **`os::isDSi()`**: running in DSi mode (PC host: built for the DSi).
- **Not done:** bigger defaults for scene / frame memory in DSi games (a DSi game raises them in
  Project Settings > Engine limits; whether a larger default fits beside DSi games' data is
  unmeasured); the resource monitor doesn't show RAM as a whole; the DSi's cameras, microphone
  quality and Wi-Fi (the peripherals step).

## Phase 16: the ROM's files and streamed music (2026-11-28)

> Walkthrough: [docs/learning/streaming.html](learning/streaming.html). Showcase: the hub's tune (`sounds/music/hub.ogg`, from
> `make_sounds.py`).

- **The ROM's files (NitroFS).** The build writes `build/nitrofs/`; ndstool packs it after the program when it has
  files (the ROM is packed on every build). `platform::openRomFile / readRomFile / seekRomFile / closeRomFile`
  (read-only, `ROM_FILES` = 4 open at once): DS, BlocksDS's NitroFS mounted on first use (`nitro:/PATH`); PC host,
  `build/nitrofs/PATH` from the game's folder. Engine-internal for now (decided: a game-facing file API later).
  The old `NITROFSDIR` Makefile variable is gone.
- **Recorded music streams.** A recording (`.wav`, `.ogg`, now `.mp3` through dr_mp3) longer than 10 s is music
  (`SoundKind::Stream`), unless `sounds/NAME.import.json` says `"stream": false`; `"stream": true` streams a short
  one; also `"loopStart"` (seconds), `"rate"`, `"mono"` (`duality/asset_pipeline/sound/sound_import_settings.h`). Effects and
  modules stay in RAM (decided: they must start at once, overlap, repeat; a module needs all its instruments).
- **Format** (`audio/stream_format.h`): IMA-ADPCM (`audio/ima_adpcm.h`, shared by encoder and player), 1 KB blocks
  each with the decoder's state, so a loop jumps to the block holding its start and skips frames. At most 32,768 Hz;
  stereo kept. dlscene `--stream-out` writes `sounds/NAME.dls`, re-encodes only when the recording or its settings
  are newer, removes stale files.
- **Playback** (`audio/music_stream.h`): the main loop (`audio::update`) reads blocks into a 32-slot ring (32 KB,
  ~1 s); Maxmod's stream (`mmStreamOpen`, timer 0, 16-bit, filled from its interrupt) calls `fill`, which decodes
  (~2% of the ARM9). The two share only two counters, each written by one side (no atomic read-modify-write: the
  ARM9 has none). A dry ring pauses the music and counts a gap (resource monitor: "Music stream gaps"). The ring
  is defined by the generated `sound.cpp` only in games with streams. `playMusic` takes modules and streams alike
  (fades, loop, volume, `musicEnded`); jingles stay modules. PC host: the same decoder mixed into the SDL output
  (nearest-frame resampling); with only streams there's no soundbank (on the DS a bank of one never-loaded sample: phase 18).
- **Not done:** Maxmod's stream buffer (8 KB) comes from the heap when a stream starts; one stream at a time;
  MP3s keep their encoder padding (loops are off by a few dozen ms: use Ogg/WAV for loops); loading art and
  effects per scene from the ROM's files.
- **Checked:** tests decode the ring bit-exactly against the file (straight, looping, starved); the PC host's mixed
  output matches the stream frame for frame. Heard in melonDS (2026-11-28).
- **Fixed with it: `repeat` is the picture's.** A WaveEffect shifts lines of a normally placed layer, so the
  showcase menu's water showed the backdrop at the screen's edges, flickering as the wave moved. `repeat` moved
  from PerspectiveEffect to Background2D and TileMapLayer (Godot's `texture_repeat`): the map filled with copies
  and wrapping, placed modulo the map (`Renderer::repeatWindow`), so it covers the screen wherever it is: line
  effects bring in more picture, and a camera can scroll it forever. Sizes that divide 512 repeat seamlessly.
- **Fixed with it: the line DMAs are armed by the VBlank interrupt.** The line table's HBlank DMA must be
  restarted before line 0 of every frame. `present` did it after its other VBlank copies, so a late main loop
  broke the frame: the music's interrupt in VBlank made it late by a few lines (lines flickered), and a dropped
  frame left the DMA unarmed, running past the table into other memory (a frame of scattered dots). Now
  `present` stages the tables before waiting (`prepareLines`, two sets in turn, never the one being read) and
  the VBlank interrupt (`vblankLines`) arms the newest each frame: a missed frame repeats the last tables. This
  also ended a race: a 17-word table was read by the DMA while the renderer rewrote it. Seen on a DS-speed
  CPU (melonDS, DeSmuME), not on a DSi at 134 MHz.
- **Dropped frames are reported** (`duality/frame_watch.h`): the VBlank interrupt counts frames
  (`platform::vblankCount()`); two or more between presents is a drop. `app::droppedFrames()`; on the DS, every
  second with drops writes a log line naming the slowest frame's longest stages; `app::showFrameTimes(true)`
  shows each stage's average, render's parts (img, spr, txt, lin) and the slowest frame on the debug layer. The
  PC host never drops (its timings aren't the DS's; the monitor says so). Decided: always on (a few
  instructions a frame; silent unless frames drop).
- **The frame was too slow, and it was the line tables.** Measured on the DS (melonDS, the showcase menu with
  music): render 11.6 ms of a 16.7 ms frame, 10.0 ms of it composing the line tables; 2 to 5 frames dropped a
  second. Fixes, measured: line 0 encoded once and copied (was: every register encoded on every line);
  `LayerEffect::beginLines()`, once a frame before the 192 `line()` calls, for what lines share (the
  perspective's sine, cosine, clamps, fog scale and its parent's `repeat`; the wave's step: no division per
  line); the 12-or-17-word check as whole words inline (`memcmp` went byte by byte); `DL_HOT` (ITCM, ARM code)
  on the line loops, the two effects' `line()` and the music decoder (its cost hid in every stage: it runs in an
  interrupt). Result: render 4.7 ms (lines 3.1), slowest frame 6.7 ms, none dropped. Tried and reverted:
  building each line once in a local (one pass, for the 4 KB data cache): 0.9 ms slower.

## Phase 17: chip sounds (2026-11-29)

Sound effects made by the DS's tone and noise channels from a few numbers, in the manner of sfxr
(docs/learning/sound.html, section 11). First of the three sound steps agreed after phase 16: chip sounds, then
Furnace music, then peripherals.

- **The hardware.** Channels 8-13 generate a square wave (8 steps a period, high for 1 to 7: the duty), 14-15
  noise (a 15-bit shift register). Three numbers a channel: rate, volume, duty. No samples.
- **The file** is `sounds/NAME.sfx.json` (`duality/asset_pipeline/sound/chip_sound_file.h`): wave, volume, frequency, slide,
  slide change, vibrato, arpeggio, repeat, duty and duty sweep, attack / sustain / punch / decay, in seconds,
  Hz and semitones. An effect like any other: `audio::play("ui/select")`, `AudioStreamPlayer`
  (`SoundKind::Chip`, `audio::isEffect`). dlscene compiles it into a `ChipSound` (`audio/chip_sound.h`,
  44 bytes: the same numbers per frame in fixed point) in the generated sound.cpp; nothing goes to mmutil.
- **One stepper everywhere.** `ChipVoice` (`audio/chip_voice.h`) turns a `ChipSound` into each frame's rate,
  volume and duty, integer-only; the DS, the PC host, the editor's preview and the tests all use it. The pitch
  is 16.16 semitones; `chipRate` converts through a 12-entry octave table and a 256-entry fraction table
  (built at compile time). A slide below the lowest tone (32 Hz) ends the sound.
- **Channels** (`audio/chip_channels.h`): squares on 8 and 9, noise on 14 and 15, taken from Maxmod
  (`mmLockChannels`) once at start-up in a game that has chip sounds. Decided: at start-up, not per sound:
  locking cuts Maxmod's note on the channel, and the lock and libnds's start travel as separate FIFO
  commands, so a lock per sound could cut the chip sound itself. Both channels of a kind busy: the older
  sound is cut off. Maxmod keeps 12 channels.
- **The DS** (`platform/nds/audio.cpp`): libnds's sound commands (`soundPlayPSGChannel`,
  `soundPlayNoiseChannel`, `soundSetFreq` / `Volume` / `WaveDuty`, `soundKill`), which BlocksDS' ARM7
  program with Maxmod also handles (checked in its disassembly: `installSoundFIFO` in `main`). Only what
  changed is sent. The rate is passed as steps a second (8 x the tone).
- **The PC host** emulates the channels (`platform/pc/ds_sound/psg_channel.h`, GBATEK's square and noise) and adds them to
  headless Maxmod's mix at the level a full-scale effect has there (>> 11: measured from its mixer's
  divisor). Checked with `DUALITY_AUDIO_DUMP`: the showcase's select sound at 660 Hz, then a fifth up, 13
  frames, peak 8 of 127 as computed.
- **The editor** (`editor/panels/assets/chip_sound_panel`): a `.sfx.json` selected in the FileSystem shows sfxr's
  controls in the Inspector: a button per kind (Pickup, Laser, Explosion, Power-up, Hit, Jump, Blip, Random:
  `duality/asset_pipeline/sound/chip_sound_presets.h`, at random within ranges), Mutate, Square / Noise, a slider per number
  (tooltips name the file's key); each change writes the file and plays it. FileSystem: New chip sound...
- **Showcase**: the menu's buttons blip when the focus moves and play a two-note chime when chosen
  (`sounds/ui/move.sfx.json`, `select.sfx.json`).
- Not yet: chip sounds in the resource monitor's Audio panel (the PC log records Maxmod effects only);
  undo for edits in the chip sound panel (the file is written directly); panning.

## Phase 18: the microphone, the battery, the backlight (2026-11-29)

The second sound step agreed after phase 16 became the peripherals (Furnace music deferred: see
"TODO: not yet designed" below). Rumble left out (slot 2: DS and DS Lite only, few own one).

- **Decided: the microphone is input and audio, not a `mic::` of its own.** How loud it is is a way of
  acting, so it's input: `input::micLevel()` (fx12, 0-1) beside the stylus position, and a `Mic` button
  (`input::Button::Mic`, bit 16, not a key) held from a threshold (`setMicThreshold`, default 0.5)
  until below three quarters of it (no flicker at the edge). Actions use it like any button,
  `{ "blow": ["Mic", "X"] }`, so a player without a microphone can press X (and the editor's input
  map lists it). What it heard is sound, so recording is `audio::`: `startRecording(Recording &)`,
  `stopRecording`, `playRecording` (an effect: volume, pitch, `stopEffect`). As Godot splits it.
- **The level** (`core/input/mic_level.h`): the mean absolute deviation from the stretch's mean,
  doubled (fx12): the converter's offset doesn't count; a blow (broadband noise, saturating) is near
  1, speech 0.2-0.6, a quiet room below 0.05. Both platforms measure with it, so the threshold means
  the same everywhere.
- **Powered only while used** (`input::micWanted()`, the app calls `platform::setMicActive` each
  frame): an action with Mic, or `micLevel()` / the Mic button asked about this frame or the last, or a
  recording. Decided: per frame, not "once asked, forever": leaving the Lantern powers it down.
- **The DS** (`platform/nds/microphone.cpp`): libnds's `soundMicRecord`, 8-bit at 8192 Hz into a
  2 x 128-sample double buffer; the ARM7 samples on its timer 1 (beside Maxmod) and the FIFO calls
  back each half (every 15.6 ms): the half is cache-invalidated (the ARM7 writes behind the ARM9's
  data cache), measured, and copied on to a recording. libnds flips the top bit: samples are signed.
  **Why 8192 Hz** (found on a DSi, 2026-11-29): there libnds reads each sample by clearing the codec's
  microphone FIFO and busy-waiting for a fresh word (two samples at 32 kHz, ~61 us) with interrupts
  off. At 16384 Hz the timer fired every 61 us: the ARM7 never left that interrupt, so no half reached
  the ARM9, the power button went unhandled, and the next FIFO round trip hung the ARM9 (a dark screen
  on leaving). At 8192 the ARM7 keeps about half its time. libnds's own example records at 8000.
- **Recordings** (`audio/recording.h`): the game owns the buffer (`RecordingBuffer<SAMPLES>`, 8 KB
  a second), so RAM goes to recording only in a game that records. Playback: Maxmod plays a sample from
  outside the soundbank (`mm_sound_effect::sample`) only as a MAS file of that one sample, its waveform
  inline after the header (BlocksDS 1.25; an `mm_ds_sample` there is refused, found on a DSi: silence).
  So a `RecordingBuffer` keeps `platform::SAMPLES_HEADER_BYTES` (324) before its samples, where the DS
  writes the header (prefix, head with one sample, its table entry, sample info with MSL ID 0xFFFF, the
  DS sample), then `DC_FlushRange`. The ARM7 also refuses any effect whose ID isn't below the bank's
  sample count, even one played from an address: a game without Maxmod sounds starts Maxmod with a
  bank of one never-loaded sample (`oneSampleBank`), not `mmInitNoSoundbank`. The PC host mixes them itself.
- **Battery and backlight** (`platform/os.h`): `os::battery()` (level 0-15, `charging`, `low()`),
  asked of the ARM7 at most once a second (`getBatteryLevel` is a FIFO round trip); `os::setBacklight`
  (0-5; `systemSetBacklightLevel` maps it per model; a DSi keeps it after power off: said in the docs).
- **The PC host**: SDL3's default recording device (`platform/pc/microphone.cpp`), M held over the
  game's window is a blow; the computer's battery (`SDL_GetPowerInfo`); the backlight dims the window.
  The resource monitor's new Console tab: the level against the threshold, a Blow button, a battery
  level to choose (to try a low-battery path), the backlight.
- **Showcase**: blowing into the microphone makes the Lantern's light gutter; holding A records up to two seconds
  (a `RecordingBuffer` in the vignette, 16 KB), B plays it back with a cave echo (a second, quieter play).
- Not yet: pitch detection; recordings in the monitor's Sound tab; 12-bit (DS) / 16-bit (DSi) samples.

## Phase 19: 3D (design 2026-11-29)

> The plan, one piece per session: [docs/3d-plan.md](3d-plan.md). Walkthrough: [docs/learning/3d.html](learning/3d.html) (pipeline,
> limits, banks, recipes, capture timeline). 3D-0 (this section) is design only.

- **Scope.** Full 3D games beside 2D (2D unchanged). Every hardware trick gets a node or property with a raw level
  beneath (dual-screen 3D by capture, render to texture, multipass, fog, toon, edge marking, shadow volumes, ...).
  Nodes -> the screen plan (BG0's role `3D` and a recipe) -> `GeometryList` / `Gx` and the 3D registers in
  `DisplayState` -> libnds; emulated on the PC.
- **The PC host is for deciding, not for exactness**: faithful enough to judge a scene by (our own renderer, needed for
  the editor's 3D viewport, which no emulator can serve and whose accurate renderers are GPL). Geometry engine exact
  (fixed point: same counts, clipping, tests, picking); rasterizer correct in what a person notices; interpolation
  and AA approximate; the per-line limit warned, not emulated. Checked against melonDS screenshots with a tolerance.
- **Models**: glTF 2.0 through cgltf (vendored); a model imports as an instanceable scene; its import settings
  `"format3d"` sets every texture's format (3D-20: Cycles-baked textures as Compressed4x4), and `"textures"` gives one
  texture its own `format3d` / `maxTextureSize`, keyed by the image's name in the glTF file; a key naming no image is
  an error (G8). **3D and 2D nodes in the
  same SceneTree**, one tree per screen as today. **The 3D look on `ScreenEnvironment`** (fog, edge colours, toon
  table, clear colour, rear plane): one 3D engine, one environment per screen. **3D physics**: our own fixed point.
- **Units**: Godot's (right-handed, Y up, -Z forward, 1 unit = 1 m, degrees shown), the geometry engine's handedness.
  World positions are `fx12` (+-524288 m, step 0.24 mm); mesh vertices are 4.12 (+-8 units). Proposed: the converter
  divides a mesh's vertices by the smallest power of two that brings its largest coordinate under 8 and stores the
  exponent; drawing it starts with that scale in its matrix (exact; precision per mesh in the cost report).
- **One 3D engine, on the main engine's BG0.** The 3D screen is the main engine's (top or bottom by the layout). The
  other screen gets 3D only by display capture on alternate frames (30 fps each).
- **The bank recipes** (proposed, for the owner's approval; drawn in docs/learning/3d.html). Textures need A-D, texture
  palettes E/F/G, 4x4 textures two banks (slot 0 or 2 + slot 1), the rear-plane bitmap two (slots 2, 3), capture an
  A-D bank in LCDC. The main engine then has six uses for five banks (A, B, E, F, G), so every 3D recipe gives 2D
  something up:

  | Recipe | A | B | C | D | E | F | G | H | I | 2D loses |
  |---|---|---|---|---|---|---|---|---|---|---|
  | R0 2D (today) | m.spr | m.BG | s.BG | s.spr | - | m.spr ext | m.BG ext | s.BG ext | s.spr ext | - |
  | R1 3D one screen (default 3D) | tex 0 | m.BG | s.BG | s.spr | m.spr 64K | m.spr ext | tex pal | s.BG ext | s.spr ext | 3D screen: half the sprites, Image layers, echo |
  | R2 big textures (4x4) | tex 0 | tex 1 | s.BG | s.spr | m.BG 64K | m.spr 16K | tex pal | s.BG ext | s.spr ext | 3D screen: half BG, 7/8 sprites, ext palettes, echo |
  | R3 all VRAM | tex 0 | tex 1 | tex 2 | tex 3 | tex pal 64K | m.BG 16K | m.spr 16K | s.BG 32K | s.spr 16K | nearly all 2D |
  | R4 + rear plane | tex 0 | m.BG | rear colour | rear depth | m.spr 64K | m.spr ext | tex pal | s.BG 32K | s.spr 16K | R1's + the other screen's C, D |
  | R5 dual by capture (default dual) | tex 0 | tex 1 | cap / s.BG bmp | s.spr grid / cap | m.BG 64K | m.spr 16K | tex pal | - | - | sub engine's own 2D; each screen's 2D drawn by main at 30 fps |
  | R6 dual, both from capture | tex 0 | tex 1 | cap | cap | tex pal 64K | - | - | - | - | all 2D |
  | R7 dual by HBlank DMA | tex 0 | tex 1 | cap / m.BG bmp | m.BG bmp / cap | m.spr 64K | m.spr ext | tex pal | s.BG 32K | s.BG 16K | sub sprites, a DMA channel (sub line table) |
  | R8 multipass (`"3DMultipass"`, built 3D-16) | tex 0 | m.BG | cap / m.BG2 bmp | cap (CPU) / m.BG2 bmp | m.spr 64K | m.spr ext | tex pal | s.BG 32K | s.BG 16K | R1's + other screen's sprites |

  | R9 dual, no swap (`"3DDual"`, built 3D-15) | tex 0 | cap / m.BG2 bmp | cap (CPU) | s.spr | m.BG 64K | m.spr 16K | tex pal | s.BG 32K | s.BG 16K | main BG0 + BG2, sub BG2, ext palettes, the backdrop DMA |
  | R10 SubViewports (`"3DViewport"`, built 3D-16) | tex 0 | cap / m.BG2 bmp | viewports (CPU) / tex 1 | s.spr | m.BG 64K | m.spr 16K | tex pal | s.BG 32K | s.BG 16K | main BG2, ext palettes; not with R9 |
  | R11 3D + echo (`"3DEcho"`, built 3D-16) | tex 0 | m.BG | s.BG | echo (CPU) | m.spr 64K | m.spr ext | tex pal | s.BG ext | s.spr 16K | R1's + sub sprites to 16 KB, no ext sprite palettes |

  R5-R7 follow Nitro Engine's three dual-screen modes (read, not copied); R8 StarDust-DS's multipass; R9 is R7's line copy
  without the swap, chosen over R5 in 3D-15 (below).
  3D-16 (2026-12-06, owner; docs/learning/3d.html 6b): render-to-texture is R10. A `SubViewport` (its first
  `Camera3D` child) takes the frame after each scene frame (`updateMode` Always) or one frame (Once, then Disabled);
  `SceneStage::build3D` schedules, `ThreeDState::viewport` tells the platform, which captures the top left 128 x 128
  into the viewport's 32 KB of the `ViewportCapture` bank (a texture slot on the scene's frames, so the texture is
  a frame old; four viewports per bank). Materials name the viewport (`albedoViewport`). Motion blur is the echo
  with R11's spare bank (`EchoLoan` with no stand-in). Multipass (R8) is part 2, designed
  after a probe (`hardware_probes/multipass/`, 2026-12-06, owner): the recipe `"3DMultipass"` turns it on;
  the left half (viewport 0..127) is captured, the right half (128..255) blended onto it at 16/16 (no overlap,
  so the sum is the picture; the HUD is never captured); C and D take turns as capture bank and main BG2.
  The left pass also draws x = 128, so the CPU clears that column before the blend; edges crossing the
  middle bend by about 1 px (accepted). One command list sent twice, each half's projection derived exactly
  from the camera's; 3D at 30 fps, about 2 frames later; refused with 3DDual, 3DViewport and the echo.
  Built (2026-12-06): bank D is `MultipassCapture` (the CPU's at rest, in C's place while it shows);
  `CaptureBanks::multipass`. `GeometryList::screenView` remembers the list's viewport and projection words and
  `drawHalf` rewrites them (clip x' = 2x + w or 2x - w); `SceneStage::process` builds the list on the left
  frame only (`SceneTree::geometry` and `rawThreeD` are nullptr on the right one) and `ThreeDState::half`
  tells the platform. The DS's `captureHalf` (VBlank) swaps the banks when a new left half swaps in, and
  captures nothing when no new list swapped in (a half drawn again would add the right half twice). The PC
  model blends as the DS does; the editor's preview draws the picture whole. Demo: `examples/multipass3d`
  (24 spheres, both faces: 3072 polygons).
  Approved 2026-11-29: 3D-1 builds R0-R3, R4 comes with 3D-18, R5-R8 with 3D-15/16; R6 only if 3D-15 finds a
  hardware reason.
- **A recipe is data; switching is the work.** A fixed recipe is nine bank settings, so a game may define its own,
  validated against the hardware's rules with a reason when refused. The work (3D-1) is that nothing may name a bank
  any more: platform init, palette copies, the echo, layoutVram, the sprite allocators and the PC emulator all read
  the current assignment, and a switch under a transition re-uploads everything. The dual-screen recipes remap banks
  every frame, so they are built-in behaviour, not tables.
- **Built (3D-1, 2026-11-29).** `platform/vram_recipe.h` is the one owner of bank letters: `VramRecipe` (nine
  `BankSetting`s: a `BankUse` and an offset), the built-ins `"2D"`, `"3D"`, `"3DBigTextures"`, `"3DAllVram"` (R0-R3),
  `recipeProblem` (the hardware's rules, with a reason), `assignVram` (per engine: background and sprite bytes from
  their start, capped at 128 KB; extended palette slots; texture slots; texture palette bytes; the echo's loan),
  `extPaletteHome`, and the register bytes (`bankControl`). `layoutVram(plan, EngineVram)` lays out what the engine
  got and refuses Image layers without BG extended palettes; the plan's `3D` role is BG0 only and costs no memory
  (on the sub engine it counts as Off). `screen_plan::change(recipe, mainPlan, subPlan)` (render/) applies a recipe:
  `platform::setVramRecipe` maps the banks and empties both sprite allocators, both screens are laid out again, every
  owner uploads again (`Texture::reuploadSprites` beside `relayout`; bitmap sprites drop their runs on
  `recipeGeneration`). Files: `"vramRecipe"` in project.json and scene files (a name or `{ "A": "Textures 0", ... }`,
  tools/vram_recipe_file.h); the converter writes the resolved recipe into every scene (format v6, 9 bytes) and checks
  the scene's plan against its recipe on its screens. The main engine's tree applies its scene's recipe on load;
  `SceneStage::setVramRecipe(recipe or nullptr, transition)` overrides it until then. 8bpp sprites on an engine
  without sprite extended palettes panic with the reason. Known limits: a recipe change from a scene load re-lays out
  the other screen too, uncovered unless its own transition covers it; a recipe change ends a running echo first (its scene's effects are already reset; 3D-8's Swarm, entered from the echoing title, panicked before).
- **The echo** needs an A-D bank in LCDC, which no 3D recipe has spare: off whenever 3D is on; 3D motion blur returns
  as a capture trick (3D-16). **DMA channels** were all taken (0, 1 line tables, 2 backdrop, 3 copies): 3D-4 shares
  channel 3 between the copies and the geometry FIFO (below); R7 takes the sub line table's.
- **Built (3D-2, 2026-11-29): the 3D maths** in `core/math/`, all `fx12`, `constexpr`, Godot's names (camelCase):
  `Vector3` (named directions `UP`, `FORWARD` = -z, ...), `Vector4`, `EulerAngles` (ints, binary radians, order YXZ),
  `Basis` (stored as columns x, y, z), `Quaternion`, `Transform3D`, `Projection` (columns of `Vector4`; perspective
  takes the vertical fov in binary radians; OpenGL's clip space, which the DS shares), `Plane`, `AABB`, `Frustum`
  (six outward planes, Godot's order; `isBoxOutside` is conservative), `GxMatrix4x3` / `GxMatrix4x4` (`toGx()`: the
  raw words of `MTX_LOAD_4x3` / `4x4`). **The hardware multiplies row vectors**, so its matrix is ours transposed:
  its rows are our columns, sent in order with no reordering. **Products sum in 64 bits and round once**
  (`Fixed::fromProductSum`), where the hardware truncates: no downward drift on the CPU; the PC's model of the geometry
  engine (3D-5) truncates like the hardware. Precision: about 0.1 % for a rotation (1/4096 per unit component), so nodes
  rebuild their basis from position, rotation and scale rather than accumulate turns, and drawing is
  **camera-relative**: R^-1 (p - c), the subtraction first (exact), so the values the hardware sees stay the size of the
  distance from the camera (3D-7; its expected precision gain turned out small: R^-1 p - R^-1 c differs only by a
  truncated step per product, the same matrix's error cancelling, docs/learning/3d.html 5f). `Basis::inverse` works at 2^24
  with the divider's 64/64 mode (`hw::div64by64`), accurate down to scales of 0.1, entries up to about 180. Inverse
  trig: `atan2Fx` (compile-time table, within one binary radian), `asinFx`, `acosFx`; `sqrtFx`. Tests: exact cases
  in `core/tests.cpp`, sweeps in `tests/core/test_math3d.cpp`.
- **Built (3D-3, 2026-11-29): textures for 3D** (docs/learning/3d.html, section 5b). `platform/texel_format.h`: the seven
  `TexelFormat`s with the hardware's values and their sizes. `render/textures/texture_3d_data.h`: `Texture3DData`, the
  hardware's layout ready to copy (texels frame after frame, Compressed4x4's block indices, the palette entry 0 first);
  `TextureData::texture3D` carries it, so one `Texture` name serves sprites and models; `TextureKind::Only3D` has no
  2D form (`Texture::acquire` panics with the reason; the editor shows it as an error). `platform/texture_memory.h`:
  `TextureMemory`, the books over the recipe's texture slots and palette bytes, on `core/memory/span_allocator.h` (a
  sorted table of 256 spans, 2 KB, instead of a bit per 8-byte block). Unmapped slots are never handed out;
  Compressed4x4 is placed as a tied pair (texels in slot 0 or 2, indices at slot 1 + n/2 or slot 1 + 64 KB + n/2);
  other textures fill slot 3, 2, 0 before 1; palettes in 8-byte (Palette4) or 16-byte steps. No owner instance yet:
  3D-4 adds the upload and decides who holds it. Converter: import settings `"use"` (`2d` / `3d` / `both`) and
  `"format3d"`; `duality/asset_pipeline/art/texture_3d_converter.h` pads to powers of two (transparent, top-left, art size kept),
  chooses the format (translucent texels: A5I3 / A3I5; otherwise Palette4 / 16 / 256 by colour count; Compressed4x4
  and Direct only when named, since the default recipe has no slot 1), packs fitting colours exactly (sorted
  palette, our code) and hands reduction and Compressed4x4 to **ptexconv** (vendored, BSD-2, built as C by
  `third_party/ptexconv/ptexconv.mk` in all four PC programs), frames stacked to at most 1024 texels.
  `decodeTexture3D` reads every format the hardware's way (tests; editor previews of 3D-only images). The asset
  report adds the 3D format, size, palette and VRAM, with warnings (slot 1 needed, colours reduced, padding).
  `Rgba`/`ArtImage` moved to `duality/asset_pipeline/art/art_image.h` (shared by both converters).
- **Built (3D-4, 2026-11-30): the command list on the DS** (docs/learning/3d.html, section 5c). `platform/gx_command.h`: the
  geometry commands (`GxCommand`, GBATEK's codes), `gxParameterCount`, and constexpr encodings (VTX_16, normal,
  texcoord, viewport, `GxPolygonAttributes`, `GxTextureImage`, PLTT_BASE, `GxSwap`, `gx_control` = DISP3DCNT,
  CLEAR_COLOR). `platform/geometry_list.h`: `GeometryList`, packed four codes to a word; a group ending on a command
  without parameters gets one zero word (GBATEK: "top-most packed command MUST have parameters"); counts vertices and
  polygons as submitted (an upper bound: the hardware's own counts follow culling and clipping, 3D-5); panics on an
  unclosed primitive (a swap with one locks the hardware up), a vertex outside +-8, a full list, a command after the
  swap. **Memory: its own buffer, not frame memory** (owner, 2026-11-30: frame memory is reset at every pass and
  shared by both trees): `DL_GEOMETRY_WORDS` (8192 words, 32 KB) in `SceneStage`; `process()` empties it,
  `render()` ends it with SWAP_BUFFERS and hands it to `DisplayState::threeD` (with DISP3DCNT, CLEAR_COLOR,
  CLEAR_DEPTH). Raw access: `SceneTree::geometry()`, the main engine's tree only (nullptr elsewhere and in the
  editor's preview). **DMA: channel 3, shared** (owner): `present()` starts the list's DMA (geometry-FIFO mode)
  before it waits for VBlank, so the swap at that VBlank shows the 3D with the 2D presented beside it; it waits for
  the DMA before returning, and every other channel-3 user (`copyToVram`, the echo) waits first. The DS powers the 3D
  engine and sets DISPCNT's 3D bit while the main plan gives BG0 the 3D role (`setThreeD`), BG0 at priority 3
  (`THREE_D_PRIORITY`, behind all 2D; owner, until 3D-8). **Textures**: `render/textures/textures_3d.h` holds the one
  `TextureMemory` (re-set when `screen_plan::recipeGeneration()` moves) and `upload()`s a `Texture3DData` through
  `platform::writeTextureMemory` / `writeTexturePalette` (the DS lends each bank to the CPU, finding it with
  `vramHome`); an `UploadedTexture3D` from before a recipe change is stale (`current()`), its holder uploads again.
  The PC keeps texture memory in `DisplayEmulator` for 3D-6. Monitor: 3D polygons, vertices and list bytes (the
  Overview's "3D" table once a scene draws 3D). `examples/cube`: a spinning cube by raw commands, a code-made
  checker texture. Not yet: the PC draws no 3D (3D-5, 3D-6); the DS's own RAM_COUNT isn't read.
- **Built (3D-5, 2026-11-30): the geometry engine on the PC** (docs/learning/3d.html, section 5d). `platform/pc/ds_display/geometry_engine.h`:
  `GeometryEngine` reads the packed list (the dummy word after a group ending without parameters, as GeometryList
  writes it) and models the DS from GBATEK in the hardware's fixed point: matrix modes (mode 2 = position and
  vector, except MatrixScale; mode 1 pushes both stacks), stacks (31 position slots, slot 31 and pointers past it set
  the error flag, one-entry projection and texture stacks), clip = position x projection recomputed on change;
  VTX_16/10/XY/XZ/YZ/DIFF on the last given vertex (POS_TEST overwrites it); lighting at NORMAL with the light bits
  latched at BEGIN, the half vector, the shininess table, DIF_AMB's "set vertex colour"; texture-coordinate modes
  0-3; primitives (strips: odd triangles turned, quads 0 1 3 2); culling; the far-plane rule; clipping
  (`platform/pc/ds_display/polygon_clipper.h`, Sutherland-Hodgman, at most 10 vertices); the viewport; 1-dot polygons behind
  DISP_1DOT_DEPTH; box, position and vector tests. Output: `platform/pc/ds_display/polygon_list.h` `PolygonList` (vertex RAM:
  whole-pixel x/y from the top, 24-bit depth, w, 6-bit colour, 1.11.4 texture coordinates; polygon RAM: vertex
  indices, facing, POLYGON_ATTR, TEXIMAGE_PARAM, PLTT_BASE; overflow; the swap's sort and depth mode), double-buffered
  like the hardware, state kept across frames. `DisplayEmulator::runGeometry` runs the frame's list while the main
  plan gives BG0 the 3D role (`platform.cpp`'s present, before render); the monitor's 3D polygons and vertices are now
  the kept counts (RAM_COUNT's), the list bytes as before. **Where GBATEK is silent, our choices** (listed in
  geometry_engine.h and docs/3d-plan.md "Made in 3D-5"): product rounding, the facing test, plane order and
  interpolation, viewport width, the depth formula, strip vertex sharing, lighting precision, texture-coordinate
  shifts, the box test. Small differences from the DS are accepted (owner): noted in docs/learning/3d.html 5d, not chased. Tests: tests/platform/test_geometry_engine.cpp (hand-worked results; the cube's own list).
- **Built (3D-6, 2026-11-30): the rendering engine on the PC** (docs/learning/3d.html, section 5e). `platform/pc/ds_display/rendering_engine.h`:
  `RenderingEngine` draws the swapped `PolygonList` into a 256 x 192 picture of `ThreeDPixel`s (6-bit colour, 5-bit
  alpha, 24-bit depth, opaque and translucent polygon IDs, fog flag) over CLEAR_COLOR / CLEAR_DEPTH: opaque polygons
  then translucent ones (alpha 1-30 or an A3I5 / A5I3 texture), each sorted by lowest then highest screen y (translucent
  in list order with manual sorting); coverage by pixel centres, top-left rule; wireframe and zero-area polygons as
  lines; colour, texture coordinates and w perspective-correct (w reduced to 16 bits), Z linear; depth less / equal
  (0x200), Z- or W-buffer; textures from `platform/pc/ds_display/texture_sampler.h` (all seven formats straight from texture
  memory, repeat / flip / clamp, nearest); modulation and decal; alpha test (`ThreeDState::alphaTestReference`, new,
  written to ALPHA_TEST_REF on the DS); translucent blending, same-ID refusal, optional depth write. The display
  emulator runs it in `runGeometry` (while the main plan gives BG0 the 3D role) and composes the picture as BG0 at
  THREE_D_PRIORITY, alpha below 31 blended with a second target at its own alpha like a bitmap sprite. The monitor
  gains "3D busiest line" (most polygons on one line: the per-line limit counted, not emulated). Added later:
  toon / highlight (3D-8, 3D-9), fog (3D-9), shadow polygons, edge marking, AA and the rear-plane bitmap (3D-10).
  `examples/cube` gains `startTurnX` / `startTurnY` and `scenes/cube_still.scene.json`, the pose
  tests/platform/test_rendering_engine.cpp compares with a melonDS screenshot (tests/data/3d/cube_still_melonds.png;
  skipped while missing). Tests: test_rendering_engine.cpp, test_texture_sampler.cpp.
- **Built (3D-7, 2026-12-01): the 3D nodes** (docs/learning/3d.html, section 5f). `nodes/3d/`: `Node3D` (position, rotation as
  `EulerAngles`, scale, visible; global = nearest Node3D ancestor's global x local, found by walking up in
  `propagate()` since parents propagate first: `InheritedState` is unchanged, 2D state passes through 3D nodes and back;
  visibility shared with 2D; `lookAt`), `Camera3D` (Perspective / Orthogonal, `fov` 75, `size`, `zNear` 0.1, `zFar`
  100, `current`: setting it clears the other cameras already in the tree, so a file's last marked wins; none marked:
  the first in tree order; `cameraProjection()`, 4:3), `MeshInstance3D` (`mesh`). **Meshes are resources**
  (owner, 2026-11-30): `render/3d/mesh.h` `Mesh` = a closed block of packed commands in the ROM + polygons, vertices,
  `scaleShift`, bounds; `Mesh::find` by name. The built-ins (BoxMesh 1 m, PlaneMesh 2 x 2 facing +y, SphereMesh 1 m
  across 16 x 8, CylinderMesh 1 x 2 m 16 segments; Godot's sizes, sized by scale; normals, no texture coordinates
  yet) are generated by the compiler: `render/3d/primitive_meshes.cpp` runs `platform/packed_command_writer.h`
  (`PackedCommandWriter<N>`, GeometryList's packing rules in constexpr) twice, the second time at the exact size.
  `GeometryList::appendPacked` copies a block in (closing the open group first) and counts it; light and material
  commands got typed methods and encodings. **The 3D renderer** (`nodes/tree/renderer_3d.h`): `SceneStage::render`
  runs it for the main engine's tree after the game's raw commands, before SWAP_BUFFERS: viewport, the current
  camera's projection, **a default light until 3D-9** (owner: one white directional light from the upper left, fixed
  to the camera; white diffuse, grey ambient), polygon attributes (light 0, front faces, solid), no texture; then per
  visible MeshInstance3D: MTX_LOAD_4x3 [Rc^-1 Rm | Rc^-1 (pm - pc)] (the basis split into rotation and scale by its
  columns' lengths; shear not represented) and MTX_SCALE (scale x 2^scaleShift: mode 2 scales the position matrix
  only, so normals keep their length). No camera: nothing. Registry: `PropType::Vector3`, `EulerAngles` (degrees in
  files, 6 bytes of binary radians), `Mesh` (by name); **scene format 7**; tweens move both new value types
  (`TweenValue` grew a third part); the editor's inspector edits them (x/y/z, a mesh list). `examples/cube`: scene
  `cube` (a Turntable script carrying the camera, the four meshes, a Spinner script by a looping `tweenMethod`) and
  scene `raw` (the 3D-4 cube by raw commands, now `RawCube`); Start switches. Tests:
  tests/nodes/3d/test_nodes_3d.cpp (transforms, current camera, meshes, the camera-relative matrix, scene files, and
  the renderer's list through the PC's geometry engine: kept faces show the winding). Not yet: texture coordinates in
  meshes (3D-9 / 3D-11).
- **Built (3D-8, 2026-12-02): 2D drawn through 3D** (docs/learning/3d.html, section 5g; decisions in 3d-plan.md "Made in 3D-8").
  On the main engine, while its plan gives BG0 the 3D role, the renderer may draw a sprite (Sprite2D, TextureButton,
  TextureProgressBar) as a textured quad for the 3D engine. **`drawAs`** (`DrawAs` Auto / Sprite / Quad); Auto picks
  a quad, in this order of reasons (`QuadReason`): asked, larger than a sprite (a stored 3D form only), behind a quad
  in the same priority band, tinted (incl. overbright), its own alpha, rotated with the 32 matrices taken, past 128.
  Mosaic sprites and sprite windows stay hardware sprites. The other screen keeps palette copies and bitmap sprites.
  **Textures**: a sprite texture acquired on the main engine also holds a *quad form* (`Texture::acquireQuad`,
  reference-counted, uploaded again on a recipe change) made at run time by `textures_3d::uploadSpriteTiles` (tiles
  untiled into rows, same indices: 4bpp -> Palette16, 8bpp -> Palette256); procedural ones share one 3D copy of the
  shared palette (`textures_3d::sharedPaletteParameter`, kept in step by `render::setPalette`); a Sprite2D may name a
  texture with only a stored 3D form (always a quad). **`render/3d/sprite_quads.h`**: `SpriteQuads` keeps the frame's
  quads (corners in 1/32 px from the 2D transform) and writes them back to front after the meshes: orthographic
  projection, 1 unit = 128 px, y offset 4097/4096 (truncation would drop an edge row), z from -4000/4096 one step a
  quad (in front of meshes), both faces, alpha and polygon IDs 1..63 for translucent quads, SWAP_BUFFERS with manual
  sorting while quads are drawn. `SceneStage::render` now adds the meshes first (the renderer checks the list's room)
  and `Renderer::setGeometry` / `emitQuads`. **BG0's priority**: `ThreeDState::priority`, from the frontmost quad's z
  like a sprite's against the image layers (else `THREE_D_PRIORITY`, 3); DS and PC read it per frame. **Overbright**:
  `Color::boost` (rgb15, the part above 1; text `"#rrggbb+rrggbb"`, binary bit 15 + 2 bytes, tweened, the editor's
  field up to 2.0); hardware sprites ignore it; a boosted quad uses ToonHighlight with gx_control::HIGHLIGHT and the
  toon table entry at its vertex red (`ThreeDState::toonTable`, written at VBlank; the PC renderer gained toon and
  highlight shading). The highlight formula follows melonDS's reading, not GBATEK's (to settle on a DS). **Monitor**:
  counters (sprites as quads, out of order, over budget, overbright left out) and a list of quads with their reasons.
  `examples/showcase` scene `swarm`: 300 tinted, turning, translucent motes around a box (X: hardware sprites, A:
  flash). Tests: tests/nodes/tree/test_sprite_quads.cpp (untiling, placement, the Auto rule, IDs, pixels through the
  PC's engines, overbright).
- **Built (3D-9, 2026-12-03): lights, materials and the 3D environment** (docs/learning/3d.html, section 5h; decisions in
  3d-plan.md "Made in 3D-9"). **`DirectionalLight3D`** (`lightColor`, `lightEnergy` 0..1, `lightCullMask`): the first
  four visible ones take the hardware's slots, directions turned into the camera's view on the CPU; a mesh's `layers`
  & a light's mask -> POLYGON_ATTR light bits. No default light any more. **`StandardMaterial3D`**
  (`render/3d/standard_material_3d.h`, a subset: albedo colour / texture, shading Unshaded / Lambert / Toon / Highlight,
  specular, emission, cull mode, uv1Scale / uv1Offset, repeat, fog, depth test equal, depth write when translucent,
  wireframe, polygon ID) is a resource: `materials/NAME.material.json` -> dlscene `--materials-out` -> generated
  materials.cpp (DS and PC host), `MaterialEntry` list, `StandardMaterial3D::find`; dlscene's scene runs and the
  editor register them at run time (`RuntimeMaterials`, duality/asset_pipeline/models/material_converter.h). PropType `Material`
  (scene format 8). `MeshInstance3D.materialOverride` holds its texture's quad form while in the tree.
  **`renderer_3d`**: a survey walk (environment, lights, which shading modes are drawn) then the mesh walk;
  `meshLook` turns a material into POLYGON_ATTR / DIF_AMB / SPE_EMI / texture image and matrix; ambient light folded
  into emission (the DS's ambient is per light); Toon / Highlight lit white with the albedo from the texture or a
  solid-colour texture (`textures_3d::solidColour`); one toon table per screen (`ShadeTable`: Toon, else Highlight;
  `Renderer::setToonTableTaken` stops overbright quads). Built-in meshes carry 0..1 texture coordinates (x 4096)
  scaled by a texture matrix per textured mesh. **`ScreenEnvironment`'s 3D group**: ambientLightColor, clearColor,
  fog (begin / end in metres -> `render/3d/fog_table.h`: offset, shift, densities filled by distance), edgeMarking +
  edgeColor, antialiasing, alphaScissorThreshold (ALPHA_TEST_REF), wBuffer, toon bands, highlight ramp.
  `ThreeDState` gained FOG_COLOR / FOG_OFFSET / FOG_TABLE / EDGE_COLOR (written at VBlank on the DS); the PC rendering
  engine draws fog (`applyFog`); edges and AA came with 3D-10. `examples/cube` scene `garden`. Meshes were copied
  into the frame's list (the sphere 2284 words), so the cube example set `DL_GEOMETRY_WORDS=16384` until 3D-9b.
- **Built (3D-9b, 2026-12-03): call lists** (docs/learning/3d.html, section 5c; 3d-plan.md "Made in 3D-9b"). A mesh is no
  longer copied: `GeometryList::callPacked` records a `GeometryCall` (own words before it, the mesh's words, count)
  in a call table (`DL_GEOMETRY_CALLS`, 256, in `SceneStage` beside the words), and the list goes out as
  `GeometrySegment`s in order (own words, a mesh, own words, ...; `segment(i)`, some empty). **DS** (owner: the
  interrupt, not a CPU loop, so a send past VBlank doesn't make the 2D miss it too): one geometry-FIFO DMA per
  segment on channel 3 with `DMA_IRQ_REQ`; the IRQ_DMA3 handler starts the next and clears `geometrySending` after
  the last; `waitForGeometryDma` waits for that flag, then the channel, and panics after 100 ms with GXSTAT, DMA 3's
  control and how far the list got (2026-12-12). Because a send can run past VBlank, nothing else may start a DMA
  on channel 3 without waiting first: libnds' `oamUpdate` did (its `dmaCopy`, 512 halfwords), took the channel
  from the list mid-segment, the list's interrupt never came and the game hung (the wizard game, casting into
  burning brambles). `present()` copies the sprite tables with the CPU instead (`copySpriteTable`). Empty segments are skipped (a count of 0
  is 2^21 words). Called words must be in main RAM (asserted: no DTCM) and flushed if the CPU wrote them (ROM data
  isn't). `platform::geometrySendTicks()`: first DMA's start to last's end, averaged in `FrameWatch` and shown in
  `app::showFrameTimes` ("3d send"). **PC**: `GeometryEngine::run(const GeometryList &)` runs the segments.
  `appendPacked` (copy) stays for raw users. Counters: `wordCount()` (own, of DL_GEOMETRY_WORDS), `wordsSent()`,
  `callCount()`; the monitor shows all three. Built-in sphere and cylinder are quad strips (sphere 480 -> 300
  vertices); the cube example's raised list size is gone, and Select there shows the frame times.
- **Built (3D-10, 2026-12-05): the special passes on the PC** (docs/learning/3d.html, section 5i; 3d-plan.md "Made in
  3D-10"). `RenderingEngine` keeps, per pixel, an edge flag and a coverage, plus a second layer beneath
  (`beneath_`) and a stencil (`shadowMarks_`). The rear plane is CLEAR_COLOR / CLEAR_DEPTH or, with
  `gx_control::REAR_PLANE_BITMAP`, slots 2 (colour, bit 15 opaque) and 3 (depth, bit 15 fog), scrolled by
  `ThreeDState::rearPlaneOffset` (CLRIMAGE_OFFSET, written on the DS). After the polygons, in melonDS's order:
  edge marking (`markEdges`: a flagged pixel takes EDGE_COLOR[id / 8] when a side neighbour, or the rear plane
  off screen, has another ID and is further), fog on both layers, antialiasing (`smoothEdges`: partly covered
  pixels mixed with the layer beneath). Antialiased opaque polygons draw every pixel they touch with its area
  covered, and a pixel hidden behind a partly covered one may become its layer beneath, so shared edges have no
  seam. Shadow polygons: the mask (ID 0) marks where it is hidden (melonDS's reading, confirmed by its
  screenshot); others draw translucent on marked pixels of another opaque ID, clearing the marks. Raw access:
  `SceneTree::rawThreeD()` hands out `RawThreeDRegisters` (nodes/tree/raw_three_d_registers.h: a `ThreeDState`
  and a `GxSwap`), which replace the environment's for the frames they're asked for in (reset with the main
  engine's scene). `TextureMemory::allocateSlot` + `textures_3d::reserveRearPlane` / `writeRearPlane` (rows) /
  `releaseRearPlane` hold the bitmap (the `3DAllVram` recipe). `examples/cube`: RawCube switches `edgeMarking`,
  `antialiasing`, `shadowVolume`, `rearPlane`, the commands in `source/raw_cube_scene.h` (shared with the test),
  scenes `cube_edges`, `cube_smooth`, `cube_shadow`, `cube_rear`, each compared with a melonDS screenshot in
  tests/data/3d/ (85 %: measured 87.27 / 86.50 / 94.18 / 97.61 %).
- **Built (3D-11, 2026-12-05): models from glTF** (docs/learning/3d.html, section 5j; 3d-plan.md "Made in 3D-11").
  `duality/asset_pipeline/models/model_converter` reads `models/NAME.glb|gltf` with cgltf (third_party/cgltf) and makes, like the map
  converter: a scene NAME (a Node3D, then a Node3D / MeshInstance3D per glTF node with its position, YXZ rotation and
  scale), meshes "NAME/MESH", materials "NAME/MATERIAL" and 3D-only textures "NAME/IMAGE" (PNG, resampled to powers
  of two). A `Mesh` is now a list of `MeshSurface`s (one per material: commands, counts, `materialId`), found by name
  through the built-ins and the `MeshEntry` list; `MeshInstance3D` resolves each surface's material when it enters the
  tree and holds one texture per surface (at most `Mesh::MAX_SURFACES`, 8); the renderer sends the matrix once and
  each surface's material and call. Triangles become strips (meshoptimizer's stripifier, regrouped by the DS's strip
  rule so no degenerate triangle is sent), the rest one triangle list; NORMAL / TEXCOORD / COLOR only when they change;
  vertex colours only on unlit surfaces. Build: dlscene `--models-out` writes models.cpp (meshes, textures; a cost
  line per model when it changes), the materials run merges the models' materials (a material file of the same name
  wins), the scene run registers the meshes by name (`ModelParts::Names`: only the glTF's JSON) and adds the models'
  scenes; duality.mk `MODELDIR` (default models). PC only: `RuntimeModels` (the editor's `ProjectAssets`), the PC
  host's scene_files makes model scenes like map scenes. `examples/cube` scene `models` (models/props.glb, made by a
  Blender script).
- **Built (G1, 2026-12-10): quads from glTF** (docs/engine-gaps-plan.md, G1). glTF stores triangles, and the DS draws a
  four-sided face as one polygon, so the converter pairs triangles back into quads (`pairQuads`) and chains the quads
  into quad strips (`makeQuadStrips`: 2n + 2 vertices for n quads, the same vertex RAM as a triangle strip and half
  the polygons). A surface is sent as quad strips, a quad list, triangle strips and a triangle list, in that order.
  The owner chose: a pair joins when the triangles share an edge (the same packed vertices, so a texture seam
  never joins), bend by at most 2 degrees (`MAX_QUAD_BEND_DEGREES`; 1 at first, raised for the look test's noisy ruin; a bent quad is drawn flat and can turn concave on
  screen), make a strictly convex quadrilateral, have one texture mapping across both (within half a texel of a
  1024 texture; normals and vertex colours may differ, which only changes how shading blends across the face) and
  follow one bone. Pairing is greedy: triangles that come one after the other in the file first (an exporter writes a
  quad that way), then the flattest. Import setting `"quads": false` keeps a model's triangles.
- **Built (3D-12, 2026-12-05): the editor's 3D view** (docs/learning/3d.html, section 5k). The owner chose: the DS's own
  engines at the view's size (no second renderer), Godot's navigation, picking from a per-pixel owner, and a third
  canvas mode (3D) that 3D scenes open in. Engine side, tooling only (the DS gains nothing, the PC host and game keep
  256 x 192): `GeometryEngine::setScreenSize` stretches the viewport's 256 x 192 over a larger picture (identical at
  the DS size), `RenderingEngine::setSize`; each polygon keeps the list call it came from (`GxScreenPolygon::source`)
  and each pixel the last drawn polygon's (`ThreeDPixel::source`); `renderer_3d::build` takes an optional `ViewPoint`
  (a point of view instead of the scene's camera) and `CallOwners` (the node per call). Editor: `OrbitCamera`
  (floats, tested), `View3DRenderer` (its own list and engines, clear colour see-through, rear bitmap off, sprite
  quads left out, redrawn only when list / registers / size / outline change; tested), `Viewport3D` (ImGui: grid and
  axes under the picture, markers for mesh-less 3D nodes, the selected camera's frustum and light's direction, a
  compass; a Camera toggle shows the DS picture through the scene's Camera3D). `PreviewScene` gained a GeometryList,
  so the Screens view draws 3D (it drew none before) and a click on a 3D pixel selects the mesh. Speed (CPU, about
  10 ms at 1577 x 865): `RenderingEngine::setThreads` draws in bands of rows, one per core, identical to one thread
  (tested); editor.mk builds the PC 3D engines and the view renderer at -O2 without UBSan (the tests keep UBSan); grid
  lines are clipped to the picture and depth-tested in the buffer's own units.
- **Built (3D-13, 2026-12-05): editing in 3D** (docs/learning/3d.html, section 5l). The owner chose: Godot-like handles per
  tool (W arrows + plane squares, E rings + a view ring, R axis boxes + a centre box; T world / local axes), Godot's
  snapping steps (1 m, 15 degrees, 10 %; the Snap toggle shared with 2D, Ctrl inverts, steps editable), a dropped
  model landing on the surface under the cursor (else the ground, else 5 m ahead), and a turning model preview in
  the Inspector. Editor only: `TransformGizmo3D` (plain C++, floats, tested: handle shapes in view pixels, picking,
  the drag by the ray's nearest point / plane hit / screen angle / distance ratio, snapping what the drag adds, the
  parent's inverse, YXZ Euler angles back from a matrix, the file's rounding), `OrbitCamera::ray` and
  `metresPerPixel`; `Viewport3D` changes the preview's live node while dragging and hands back one
  `SetPropertiesCommand` at the end (Esc restores), `dropPoint` from the view renderer's depth; `CanvasPanel` maps the
  tools, T, the 3D toolbar (Local, Snap, steps) and drops (`asset_drag::MODEL`, also accepted by scene tree rows).
  Models in the FileSystem: `ProjectFileKind::Model` (models/NAME.glb names scene NAME; subfolders give meshes only),
  a coral cube icon, `modelReport` (asset_report, tested), `ModelPreview` (the model's scene in a third PreviewScene
  on the sub engine, unloaded when the Inspector stops showing it; `PreviewScene::rebuild` with an engine now resets
  only that engine's screen effects), `CanvasTextures::view3D` slots. File import: .glb / .gltf go to models/, a
  .gltf's buffers and images come along (tested).
- **Built (3D-14 part 1, 2026-12-05): skeletal animation** (3d-plan.md "Made in 3D-14"). The owner chose: our own
  player with DSMA's method rather than DSMA's runtime (which writes the geometry registers itself, out of order
  with the GeometryList and invisible to the PC host and editor); Godot's node layout; 15 samples a second by
  default; one bone per vertex, the heaviest. Data: `BonePose` (render/3d/bone_pose.h: 16-bit model-space position
  and quaternion, `blendPoses`, `gxMatrix`), `SkeletonData` / `AnimationData` with entries like `MeshEntry`
  (render/3d/skeleton_data.h, animation_data.h), `Mesh::boneCount`. Nodes: `Skeleton3D` (names its skeleton, shows
  the rest pose or an animation's frame), `AnimationPlayer` (a Node: skeleton path, library, autoplay,
  speedScale, play / pause / stop, `animationFinished`). The renderer gives a skinned MeshInstance3D whose parent
  is a Skeleton3D with its bones: load + scale the mesh matrix, store it in slot 30 - n, then per bone restore,
  multiply 4x3, store in slot 31 - n + k; the surfaces' packed words restore a bone's slot before its vertices,
  with the normal sent again after each restore (the DS lights at NORMAL). Converter: one skin per model (at most
  30 bones), vertices = bone scale x inverse bind x position (normals likewise), the skeleton's one scaleShift
  covering vertices and every pose; animations sampled from glTF's step / linear / cubic channels, rotations kept
  on one hemisphere; import settings `animationFps`, `playOnce`; the scene gets a Skeleton3D (skinned meshes
  under it) and an AnimationPlayer, bones and bare armatures are no nodes. examples/cube `animation` scene,
  models/walker.glb from models/walker_blender.py. Part 2: crossfade, BoneAttachment3D, the editor, docs 5m.
- **Built (3D-14 part 2, 2026-12-05): crossfades, attachments, the editor** (3d-plan.md "Made in 3D-14 part 2"; the
  owner chose all four recommendations, then to build adding nodes inside an instance in this piece). `AnimationPlayer`:
  `play(name, blendTime)` + `defaultBlendTime` (the old animation keeps advancing, the weight moves linearly; mid-fade,
  from whichever weighs more), `animationStarted`, public `advance(seconds)`, `currentAnimationLength`;
  `Skeleton3D::showBlend` / `boneTransform`. `BoneAttachment3D` (`boneName`) is placed in its own `propagate()` (the
  transform pass after every process(), so never a frame late), global = skeleton x bone exactly
  (`Node3D::replaceGlobalTransform`), position / rotation overwritten. Configuration warnings get the parent's type
  (`WarningNode::parentType`): an attachment away from a Skeleton3D, a player without skeleton or library. Inspector
  hint tags `@animation` and `@bone` (doc_extractor, TypeCatalog, PropertyEditor lists). Editor: an AnimationPlayer's
  Inspector lists its animations with Play / Stop (`editor/canvas/preview/animation_preview`: the preview tree's player advanced
  by the editor's clock, ended by any rebuild, Stop rebuilds), the model preview plays a chosen animation, icons
  Skeleton3D / BoneAttachment3D / AnimationPlayer (3D coral). **Nodes added inside an instance** (Godot's editable
  children): the converter always accepted a parent path into an instance; the editor now does too.
  `scene_paths::childrenAt` / `placePath` / `uniqueChildNameAt` / `insertionIndexAt` work on a parent path;
  `SceneDocument::parentOf` gives the owning instance for such a node and `innerParentOf` the place, `childrenOf`
  keeps to its own children, `childrenInside`, `siblingsOf`; Add / Move commands take an inner place and the instance's
  own names there (`insideChildNames`); the tree draws added nodes under the inside rows and takes drops there.
  examples/cube `animation`: a lantern in Walker's right hand, A crossfades Walk / Idle (`AnimationSwitcher`).
- **Built (G4, 2026-12-11): animation layers, a queue, markers** (engine-gaps-plan.md G4; the owner chose all four
  recommendations). A second `AnimationPlayer` on the same skeleton with `boneMask` (a bone name: it and every bone
  below it; one masked player a skeleton, a second panics) drives `Skeleton3D`'s masked layer
  (`showMasked` / `hideMasked`), where "nothing" is the base's pose, not the rest pose. Poses are model-space, so the
  masked layer is **re-rooted**: once a frame (cached until a layer changes) the turn and shift taking the layer's pose
  of the mask's parent bone onto the base's, applied to every masked bone, so the torso rides the walking hips; cost
  one quaternion product and one rotated vector per masked bone. `queue(name)`: one slot, played when a one-shot
  ends or a loop comes round (defaultBlendTime); play / stop / fadeOut forget it. `fadeOut(blendTime)`: a crossfade
  into nothing (rest pose, or the base for a masked player). **Markers** come from the model's import settings
  (`"markers": { "CastStart": { "Fire": 0.25 } }`, seconds; Blender's glTF export drops timeline markers), stored
  as `AnimationMarker`s in samples (a looping animation's end is its start); `markerReached(player, name)` as time
  passes one, in order, before `animationFinished`. The Inspector offers the model's bones for `boneMask`.
  examples/looktest: the wizard walks slower while casting, the cast on `UpperBody` (mask "Spine").
- **Built (3D-15, 2026-12-05): 3D on both screens** (docs/learning/3d.html, section 6; 3d-plan.md "Made in 3D-15"). The owner
  chose no swap over Nitro Engine's R5, after a raw probe (`hardware_probes/dual_3d`) proved it in melonDS. Recipe `"3DDual"` (R9):
  two new `BankUse`s, `MainCapture` (B at 128 KB of main BG memory) and `SubCapture` (C, the CPU's), validated (one of
  each, MainCapture clear of MainBg); `assignVram` gives `DualCapture` and per engine `bg2ShowsCapture` (main: plan's BG2
  must be Off) / `bg2Draws3D` (sub: the `3D` role on BG2; `layoutVram` places its 512-byte line,
  `VramLayout::threeDLineOffset`: block 0's Image-map room, a free block, or the pool's last 8 tiles). `SceneStage`
  alternates `threeDEngine()` each frame (`SceneTree::geometry()` / `rawThreeD()` follow it), sets
  `ThreeDState::picture`, and turns sprites-as-quads off. DS (`platform.cpp`, `dualFrame` in the VBlank interrupt): a
  queue of sent lists says which picture swaps in (one per VBlank: an older one, or the newest if all sent); per
  frame the MainCapture bank's mapping, BG0 / BG2 shown, `DISPCAPCNT` (3D only, into B or C), and the line DMA on the
  backdrop's channel (C + 512 into the line at each HBlank, line 0 by the CPU); BG2 placements forced (main identity,
  sub PD 0 at the line's row) in the line tables too. PC (`DisplayEmulator`): each engine's capture kept as 15-bit +
  alpha bit; the bottom shows its old capture on its own frames, as the DS does. A Single main scene arriving with a new
  recipe and no scene on the other screen lays that screen out all Off if its old plan doesn't fit (the start).
  examples/dual3d. Known limits: the raw 3D registers are shared by both trees; translucent 3D over 2D flickers on the
  top (captured opaque); no backdrop gradients; the 3D layers don't slide.
- **Designed (3D-19, 2026-12-06): 3D collision and bodies** (3d-plan.md "Made in 3D-19"; the owner chose each
  recommendation). Moving shapes are spheres and capsules (moving boxes later); fixed shapes any of sphere, box,
  capsule, convex hull, mesh triangles, world boundary. One primitive, as Phase 12: a shape is a convex core grown by
  a radius, and a moving point or segment is cast against the other's core grown by both radii, feature by feature
  (faces linear, edges and corners quadratic), in integers. Mesh collision from glTF nodes named `-col` / `-colonly`,
  with an X/Z cell grid built by the converter. The shape is the object's property, as in 2D; a separate
  `PhysicsServer3D` (`SceneTree::physics3d()`); nodes in `nodes/3d/physics/`; metres in fx12.
- **Built (3D-19 part 1, 2026-12-06): casts and nodes.** `core/math/geometry/rounded_core.*`: `ConvexCore` (corners,
  face normals, a `CoreTopology`: point, segment, triangle, box), `castPointCore` / `castSegmentCore` /
  `castPointPlane`, `coreDistance` / `coreSegmentDistance`, `coresOverlap` (separating axes, for two boxes). A
  contact counts only if the motion goes into the surface by more than about 1 mm per step (grazing contacts, such as
  a mesh's inner edges, are ignored); on a tie the surface run into less wins. Motions over 4 m are cast in pieces;
  each hit also returns `travel` (the motion before contact, rounded towards zero), finer than `motion * t` on long
  rays. Nodes in `nodes/3d/physics/`: `CollisionObject3D` (`shape` Sphere / Box / Capsule / WorldBoundary,
  `radius`, `halfSize`, `height`, `layer`, `mask`; no one-way in 3D, as in Godot), `Area3D`, `PhysicsBody3D`
  (`moveAndCollide`, `KinematicCollision3D`), `StaticBody3D`, `RayCast3D` (default target (0, -1, 0)).
  `PhysicsServer3D` (`nodes/tree/physics_server3d.*`) copies PhysicsServer's overlap bookkeeping (a shared template
  would remove the copy). Convex hulls come with mesh shapes in part 2 (Godot's `-convcol` hint).
- **Built (3D-19 part 2, 2026-12-06): characters and mesh shapes.** `CharacterBody3D` is CharacterBody2D's
  `moveAndSlide` in 3D (metres per frame; floor snap 0.1 m). `CollisionShape3D::Mesh` + `collisionMesh`
  (`PropType::CollisionMesh`, written by name): a `CollisionMesh` (`core/math/geometry/collision_mesh.*`: vertices
  in fx12, uint16 triangles, an X/Z grid of cells listing triangles; `CollisionMeshEntry` registers it) placed by
  the body's global transform. Queries take their path's box into the mesh's space and cast against the triangles
  in the cells under it (a triangle in two cells was tested twice; see G6 below). Sphere and capsule areas detect a mesh; box
  areas and meshes don't. The converter (`asset_pipeline/models/collision_mesh_builder.*`) splits edges over
  16 m, drops slivers and picks the smallest cell (0.5 to 8 m) averaging 8 triangles. A glTF node `X-col` becomes
  MeshInstance3D `X` with a StaticBody3D child; `X-colonly` a StaticBody3D `X` whose mesh isn't drawn. Convex
  hulls (`-convcol`) are not built.
- **Built (G6, 2026-12-11): SpringArm3D, and cheaper mesh casts.** `SpringArm3D` (`nodes/3d/physics/`, Godot's) holds
  its children at the end of an arm along its +z (`springLength`) and pulls them in when a ray along it meets a body
  (`mask`, `exclude`), stopping `margin` short; in at once, out eased (`extendEase`). It works in `propagate()`, as
  BoneAttachment3D does, so it starts from this frame's parents. **Decided: one ray and a margin, not a swept
  sphere.** Measured in melonDS on the look test's ruin with the camera turning: a sphere 2.0 ms a frame on average
  (6.0 ms at worst), 1.1 ms (3.0) after the two culls below; the ray 0.23 ms (0.64). The ray only checks the arm's
  line, so a wall alongside it, nearer than the camera's `zNear`, can be cut away; five rays (centre and the near
  plane's corners) would cover that if a level needs it. `castMesh` changes, for every caller: (1) each triangle is
  tested once (over half the exact tests were repeats from neighbouring cells); (2) a triangle whose bounding
  sphere is farther from the path than the moving core's reach is skipped before the exact test; (3) a point
  (radius 0: rays) takes its own path, worked in the mesh's metres from the stored planes, with exact integer edge
  tests (watertight across shared edges) and the cells walked row by row along the ray, each with the box of the
  ray's piece over that row. What remains is reading the cells' triangle lists (about 60 entries a frame there);
  finer cells or stored triangle boxes would cut it, at a cost in ROM.
- **Built (G7, 2026-12-11): Sky3D.** The MeshInstance3Ds under a `Sky3D` (`nodes/3d/`) are the sky: the renderer
  draws them first, seen from the node's origin with the camera's turn only (so the sky never comes nearer or
  slides), in tree order, never culled, sorted or picked. **Decided: the sky is pushed to the back of the depth
  range, not drawn without depth.** Opaque polygons always write depth on the DS (POLYGON_ATTR bit 11 lets only
  translucent ones skip it), and the order of opaque polygons doesn't change the render time. The sky gets its own
  projection, `Projection::atTheBack`: clip z = w x 4095/4096, so every sky pixel lies just in front of the far
  plane whatever the mesh's size, and the near plane moves to the camera. With `wBuffer` the depth is w itself, so
  the whole projection is also multiplied by zFar (the picture unchanged): sky points 1 m or more away then lie
  behind everything (checked in the PC model only). The projection is loaded between a PUSH and a POP of the
  projection stack (one entry on the DS), and `GeometryList::viewProjection` records it so multipass's `drawHalf`
  narrows it with the screen's. Cost: 16 + 3 words of commands; the dome's polygons as before. Decided with the
  owner: a node, not a ScreenEnvironment property (a sky of several meshes and materials works as it is).
- **Built (G10, 2026-12-12): Sprite3D and AnimatedSprite3D.** Pixel art standing in the 3D world
  (`nodes/3d/sprites/`): one textured quad each, through the camera's projection and the depth test, so a
  character passes behind a wall and shrinks with distance (the screen-space quads of `render/3d/sprite_quads.h`
  can't). The texture is a Sprite2D's art in its quad form (`Texture::acquireQuad`, held while in the tree). The
  renderer keeps opaque sprites for one run after the walk (up to 64, so a run of one look shares a BEGIN) and
  sorts see-through ones among the translucent meshes by their pivot. **Decided with the owner:** three
  billboard modes, Upright the default (turns about the vertical axis only: stays standing as the camera
  tilts), Full and Fixed (the node's own x-y plane); the pivot is the picture's bottom middle, plus an `offset`
  in texels; the size is `pixelSize` metres per texel, with `Camera3D::pixelSizeAt(distance)` giving the value
  that is pixel-exact at a distance (fx12 rounds it to 1/4096 m: under a quarter pixel across 64 texels);
  AnimatedSprite3D now, its stepping shared with AnimatedSprite2D in `render/textures/texture_animation_playback.h`.
  **Decided with the owner (found in the example: a robot walked backwards once the camera went round): the
  node's turn is the character's facing.** In Upright and Full the node's +x is the art's right in the world;
  the picture is mirrored when that points to the camera's left (its x in the view below 0), and `flipH`
  mirrors on top. Side-view art is drawn facing right; scripts turn the node to where it walks.
  **Decided: each quad gets its own position matrix** (identity, then a translation to its pivot, 5 words), its
  corners sent relative to it in VTX_16's full precision; particles' shared scale-by-16 matrix would place an
  edge only to 4 mm, an eighth of a texel at the default size. The matrix changes inside a BEGIN, as skinned
  meshes' restores already do. Cost: 26 words and 1 polygon a quad like the one before it (38 with a new
  texture, palette and attributes). Not pickable by pixel in the editor's 3D view (its own-word polygons have no
  call owner): its marker selects it. Example: `examples/cube`, scene `sprites` (replay `sprite_crowd.txt`
  shows 64).
- **Built (G11, 2026-12-12): no VRAM writes under the shown frame.** Game code runs while the
  hardware draws the last frame, so sprite VRAM and the image tile pool are kept by a `FrameSafeAllocator`
  (`platform/frame_safe_allocator.h`, DS and PC host alike): a run freed during a frame stays taken until
  `present()`; a run allocated and freed in one frame is free at once. A write into a run allocated since the
  last `present()` goes to VRAM at once; any other goes to a per-engine `VramWriteQueue`
  (`platform/vram_write_queue.h`; a later write to the same place replaces the earlier, writes into a freed run
  are dropped) that `present()` copies in VBlank after the label tiles, up to a byte budget (the rest the next
  VBlank, logged). Its sources must stay put until then: an `ImageTexture`'s storage does; bitmap sprites,
  whose pixels share one buffer, instead move a remade copy to a new run and free the old one (no room: the
  old picture stays a frame). Decided with the owner: an allocation that fits only by releasing the waiting
  frees releases them and blanks that screen for the rest of the frame (master brightness, logged), never
  panics. The PC model (`DisplayEmulator::commitFrame`) does the same, draws the blanked frame black, and logs
  once per run a write that reaches blocks the committed frame shows. Measured in melonDS: 12 KB of queued
  rewrites copy in 465 us (8 lines, about 1.5 KB a line), so the 32 KB budget costs about 21 of VBlank's 71
  lines. Check scene: `examples/vram_swap` (art changes once a second, then a 200 ms stall): the flash
  shows before G11 and not after (melonDS, owner, 2026-12-12).
- **Built (3D-19 part 2, 2026-12-06): shapes in the editor, the walking demo.** The 3D view draws every
  CollisionObject3D's shape as lines (`editor/canvas/view_3d/collision_shape_lines.*`, the 2D shape green; the
  selected one bright): depth-tested like the grid, but a hidden part shows at a quarter (`ViewLine::behindAlpha`)
  and a line lying on a surface counts as in front (`ViewLine::onSurfaces`), so a `-col` mesh's edges show on
  the floor drawn from it. The scene run registers the models' collision mesh names as it does their meshes'
  (it read only the JSON, so a scene naming "level/Ground" failed). examples/cube's "walk" scene: a
  CharacterBody3D (`WalkingPlayer`) with the walker model and a following camera, on `models/level.glb`
  (made by `models/level_blender.py`: ramp, platform, a too-steep slope, walls, pillars).
- **Built (3D-17 part 1, 2026-12-06): culling and translucent order.** `platform::runGeometryTests` runs a short
  packed list of matrix commands and BOX_TEST / POS_TEST / VEC_TEST on the geometry engine and returns the
  results (`GxTestResults`). The DS writes the words to the FIFO itself between VBlank and the frame's send (the
  engine is idle then); while a sent list's SWAP_BUFFERS still waits for VBlank (`swapWaiting`) or 3D is off it
  runs nothing and says so, and the renderer draws everything. The PC hosts run a `GeometryEngine` of their own;
  dlscene runs nothing. The renderer (`renderer_3d`) loads the projection and GBATEK's setup once per frame
  (`prepareCulling`), then box-tests each MeshInstance3D's bounds (scaled to a quarter so corner + size fits 16
  bits) before adding it. GBATEK: the test sees only the box's faces, so a box around the whole view volume
  tests outside; then the point on the camera's axis halfway between near and far decides (`viewPointInBox`),
  which is exact. Skinned meshes aren't tested. Translucent meshes (alpha 1..30, or an A3I5 / A5I3 texture) are
  added after the walk, farthest first by their origin's view depth (up to 64; past that in tree order), and the
  frame swaps with manual sorting. Tests: tests/nodes/3d/test_culling_3d.cpp.
- **Built (3D-17 part 2, 2026-12-06): rays, picking, budget warnings.** `Camera3D.projectRayOrigin/Normal`
  (Godot's) through `Projection::pointAtDepth`, the camera-space point under a screen position at a depth.
  `Camera3D::pickMesh(point, layers)` (`renderer_3d::pick`): the camera's projection narrowed to 5 x 5 pixels
  around the point (`pickProjection`, x' = s (x - c w) as gluPickMatrix), then per visible mesh one test
  list: BOX_TEST of its bounds and POS_TEST of the box's centre; the nearest by clip z wins. A box enclosing
  the whole pick line (the camera inside it, found by the same fallback point, now on the pick line) counts
  as behind every other hit, so a room never hides what stands in it. Boxes, not triangles; skinned meshes
  by their rest box; nullptr when the engine wasn't free. Budget: the monitor shows meshes culled; the DS
  logs one line a second when DISP3DCNT says polygons were dropped or a line came out late (its own copy of
  the flags; `threeDLoad`'s stay the game's). No per-line threshold until the DSi measurement (O-8).
  Demo: examples/cube `run pc pick` (a Single scene that moves itself to the touch screen).
- **Built (3D-18 part 1, 2026-12-06): shadow volumes.** The raw level is a material flag,
  `StandardMaterial3D::shadowVolume`: the renderer sends each surface twice, its back faces as the mask (shadow
  mode, ID 0) and then its front faces as the shadow (shadow mode, the material's polygonId, 0 counting as 1,
  alpha at most 30, unlit, untextured). A mesh with such a material is deferred like a translucent one, and
  shadow volumes come first among the deferred meshes, so they darken only solid surfaces, each mask right
  before its shadow, with manual sorting. The node is `ShadowVolume3D` (nodes/3d): `mesh` (none: the built-in
  cylinder) and `shadowColor`. It builds its material on each call, taking the ID of its parent
  MeshInstance3D's first material, so the caster isn't darkened (owner's choice over an explicit ID). It is
  box-tested like a mesh. examples/cube `walk`: a volume under the player, 2 m down. Tests:
  tests/nodes/3d/test_shadow_volume3d.cpp (one renders a whole frame through the PC model).
- **Built (3D-18 part 2, 2026-12-09): outline colours.** A material's `outlineColor` (alpha 0: none, the
  ScreenEnvironment's `edgeColor` and its polygonId as it is). The DS has one edge colour per group of 8 polygon
  IDs, so the renderer gives each outline colour in the frame a group, from 7 down, and the polygon ID becomes
  the group's with polygonId's low 3 bits; it writes EDGE_COLOR after the walk. Plain materials should keep
  small polygonIds. Past 8 colours, or a clash with a plain material's group, the outlines share a colour and
  `Frame3D::outlinesLeftOut` counts it (the monitor's "3D outline colours wrong"). ShadowVolume3D copies its
  caster's outlineColor, so the shadow still skips the caster. Tests: tests/nodes/3d/test_outline_colors.cpp.
- **Built (3D-18 part 2, 2026-12-09): `RearPlane3D`** (nodes/3d), the rear plane bitmap as a node: `texture`
  (a Direct 3D texture, up to 256 x 256, smaller ones repeat), `depthMap` (none: `depth`), `depth`,
  `scrollX` / `scrollY` (CLRIMAGE_OFFSET). Depth is in metres from the camera (owner's choice over the raw
  15-bit value): a grey level runs linearly from zNear (black) to zFar (white), through a 256-entry table of
  `fog_table::depthAt`, so no pixel needs a division. Depth maps keep 256 levels with the import setting
  `"depthMap": true` (`bakeDepthMap`: a Palette256 texture whose texel is the grey level; a Direct image
  would keep 32). The renderer finds the last one in the tree and calls `write`, which rewrites slots 2 and
  3 (256 KB) only when the textures, `depth`, zNear / zFar, the depth mode, fog or the VRAM recipe changed.
  Needs "3DAllVram". Tests: tests/nodes/3d/test_rear_plane3d.cpp (a box in front of and behind it).
- **Built (3D-21, 2026-12-10): particles.** Layers are data (`render/3d/particle_layer.h`), written in
  `effects/NAME.effect.json` and converted by dlscene into a generated effects.cpp (`--effects-out`,
  `asset_pipeline/models/effect_converter.h`), one `ParticleEffect` each; a layer is named "EFFECT/LAYER".
  A `ParticleEmitter` runs one layer with no division per particle (per-second rates become per-frame steps
  by a multiply, ages are fractions of each particle's life in 1/65536). The stage holds one fixed pool
  (`DL_PARTICLES`, default 384), handed out in blocks of 32; a layer short of room thins out (births replace
  its oldest) rather than panicking. `Particles3D` (nodes/3d) holds up to 4 layers from an `effect` or from
  code (`setLayer`, with tint, speed and emission scales), `emitting`, `oneShot` (bursts, and steady rates
  for one lifetime), `localCoords`, the `finished` signal. Drawing (`render/3d/particle_quads.h`): the CPU
  turns each centre into the camera's view and sends four corners under a scale-by-16 matrix (VTX_16 holds
  -8..8; particles reach 120 m, at 4 mm). POLYGON_ATTR only takes effect at BEGIN, so the polygon ID range
  picks the drawing: one ID, overlaps don't build up and alphas round to 8 levels (at most 8 BEGINs); a
  range, overlaps blend and each particle has its own BEGIN. About 16 and 17.5 words a particle. Default IDs
  48-63, away from sprite quads' cycle and materials. Layers with translucency go among the translucent
  meshes by the node's origin; Cutout-only nodes draw at once. The monitor has "Particle room" and
  "Particles drawn". Not yet: a `Particles2D` sharing the simulation; effects in the editor's preview (no pool
  there, and effects aren't loaded at run time); texture frames need an Aseprite file (PNGs are one frame).
  Tests: tests/render/test_particles.cpp, test_particle_quads.cpp, tests/nodes/3d/test_particles3d.cpp,
  tests/asset_pipeline/test_effect_converter.cpp. Demo: examples/cube `sparks`.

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
TABLE` (a row of another table, written as its id, read as a pointer). A cell a row leaves out is 0,
"", false, no tags or no row. The build's tables run (`asset_pipeline/tables/tables_converter.h`) writes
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
`satchel` (`tables::items::potion.heal`). Weighted random tables (F14b) come next.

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
| Input | DSi power button (`setPowerButtonCB`, ARM7 only; default: soft reset) | No | Later: a last chance to store a save; needs ARM7 code |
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
| - | Groups (G5, 2026-12-11): a node's groups are `core::hashName` IDs in one fixed table of 128 {group, node} pairs shared by both trees, kept while the node exists (in the tree or not); queries scan the table and skip nodes outside the asking tree | 1 KB of RAM, no bytes on `Node` (the count shares padding with two bit-field flags). A scene file's `"groups"` key, version 9 of the binary; the inspector adds and removes them |
| - | Dialogue in ink (D0/D1, 2026-12-13): inkcpp vendored with fixed limits, stories compiled into the ROM's files by inklecate and dlstory | No format of our own. +118 KB of ARM9 code in a game that plays a story, nothing in one that doesn't; worst line 3.6 ms on the DSi |
