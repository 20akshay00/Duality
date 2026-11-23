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
    app.h/.cpp             the frame loop (app::run)                                shared everywhere
    core/                  assert.h, input (platform-neutral queries), tests.cpp   shared everywhere
      math/                Fixed, Vec2, Transform2D, trig (own sine table),
                           intrinsics.h (hardware divider/sqrt on DS, plain C++ elsewhere)
      memory/              BumpAllocator (later: pools)
    scene/                 Node, Node2D, Sprite2D, SceneTree (later: registry, loader)
    render/                DS renderer: nodes -> DisplayState                       per console
    platform/
      platform.h           the interface the engine calls
      nds/                 DS implementation: input, VBlank, crash screen, ...      per platform
      pc/                  (phase 2) SDL window imitating the nds layer
  examples/
    node_tree/             step 1b demo: node tree, inherited transforms and visibility
  tests/                   run-time unit tests, compiled and run on the PC (tools/test.cmd)
  duality.mk               the whole build; games include it
  tools/                   build.cmd / run.cmd (native Windows BlocksDS), test.cmd,
                           default icon; later: scene converter
  docs/                    this file, cpp-reference.html
  editor/                  (phase 3) ImGui editor
```

Dependencies point downward only: game -> scene -> core; render -> platform.
Game code never includes `platform/`. Folders get subfolders by topic as they grow
(as `core/` now has `math/` and `memory/`). Engine macros use the `DL_` prefix.

## Using duality from a game

Games live in their own repositories next to this one (e.g. `dsbrew/crossfire` beside
`dsbrew/duality`). A game's Makefile is a handful of lines:

```make
NAME       := mygame
GAME_TITLE := My Game
DUALITY    := ../duality
include $(DUALITY)/duality.mk
```

`duality.mk` compiles the game's `source/` and the engine's sources together into one ROM, with
objects under `build/game/` and `build/engine/`. The engine is deliberately not a prebuilt static
library: the linker drops unreferenced object files from static libraries, which would silently
remove self-registering code such as node types in the registry. Each project has small
`build.cmd` / `run.cmd` files that call `duality/tools/`.

A git submodule (pinning an engine version per game) is possible later, once versioning matters
more than editing engine and game together.

## Testing

Two layers:

1. **Compile-time tests**: `static_assert`s in `duality/core/tests.cpp`, evaluated by the compiler
   on every build (DS and PC). Only for code that can run at compile time.
2. **Run-time tests on the PC**: `tests/*.cpp`, built with an ordinary PC compiler
   (GCC 14 in `C:\MinGW64`; override with `HOST_CXX`) and run natively by `tools\test.cmd`.
   Self-registering `TEST(name)` functions, `CHECK(cond)`, and `CHECK_PANICS(statement)`; in the
   PC build `DL_ASSERT` throws instead of halting, so expected panics are testable.

**The tripwire:** the PC test build compiles every engine source except `duality/platform/nds/`.
So engine code outside `platform/` must never include `<nds.h>` (or any libnds header); if it
does, the test build fails. `core/math/intrinsics.h` is the one exception inside `core/`: it picks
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
  deterministic and bit-identical across platforms. Done: `duality/core/math/fixed.h`.
- `Vec2`: two `fx12` with the usual operators; lengths via the hardware square root unit.
- Angles: `int` binary radians, 32768 = one full turn (wrapping is free). `sinFx` / `cosFx`
  from our own 257-entry quarter-wave table built at compile time (linear interpolation; within
  one fx12 step of exact everywhere, tested), so they also work in `static_assert`.
- `Transform2D`: 2x2 `fx12` matrix plus translation; composition, construction from
  position/rotation/scale, applying to points. A flip is a negative scale.

## Nodes

```cpp
class Node {
    Node *parent, *firstChild, *lastChild, *prevSibling, *nextSibling;
    virtual void ready();     // after the node and its children have entered the tree
    virtual void process();   // every frame, parents before children
    void addChild(Node&);  void removeChild(Node&);  void removeFromParent();
    void queueFree();         // deferred to the end of the frame
    /* children(): range for `for (Node& c : node.children())` */
};
class Node2D : public Node { Vec2 position; int rotation; Vec2 scale{1, 1}; bool visible = true;
                             const Transform2D& globalTransform() const;
                             bool isVisibleInTree() const; };
class Sprite2D : public Node2D { TextureRef texture; Screens screens = Screens::Top; int z = 0; };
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
- **Later:** `CollisionShape2D` (rectangles and circles, fixed point), `Area2D`, `Camera2D`,
  text, tilemaps.

## Type registry and properties

C++ has no runtime reflection, but scenes are runtime data: the loader receives the string
`"Bow"` and must construct a `Bow`, then set its field `"draw_strength"`. So each node class
registers a table entry:

```cpp
DL_NODE(Bow, Node2D)
DL_PROPERTY(Bow, draw_strength)
// -> { name "Bow", base "Node2D", size, constructor-in-place,
//      properties: { "draw_strength", Fx12, offsetof(Bow, draw_strength) } }
```

Property types: `int`, `bool`, `fx12`, `Vec2`, enums, `TextureRef`.
Used by the scene loader (construct and set fields), the editor (node list and inspector) and
the converter (validation). One source of truth; no C++ parsing.

## Scenes

- Editor format: JSON, `game/scenes/*.scene.json`. A list of nodes with type, parent and property
  values.
- The converter compiles each scene to a compact binary (type and property names become IDs,
  values become fixed point). The DS never parses JSON.
- DS: binaries are embedded in the ROM, later moved into NitroFS. PC host: reads the JSON directly,
  which enables hot reload.
- On the DS, scenes are fixed at build time but still instantiated at run time, by the same
  loader the PC uses. Reasons: one code path for both platforms; only the current scene's nodes
  occupy RAM (scenes compiled into C++ would keep every scene's nodes in static memory at once);
  and level files can be swapped without relinking.
- What *is* baked in: the converter knows every node's type, so it can compute each scene's exact
  memory requirement (using the DS's `sizeof` values, exported from the registry) and fail the
  build if a scene exceeds its budget, instead of the DS failing at load time.
- Instantiation: reset the scene memory; construct nodes from the registry; set properties;
  link the tree; call `ready()`.
- `SceneTree::changeScene(name)` takes effect at the end of the frame.
- Start in a chosen scene: `START_SCENE` compile flag (`run level3`), and a touch-screen scene
  picker in development builds.
- Later: scenes nested inside other scenes (instancing).

## Memory

- **Scene memory** (a `BumpAllocator`): all nodes of the current scene come from one fixed block; it is freed as a whole
  on scene change. No fragmentation, nothing to leak.
- **Pools:** `Pool<T, N>` for objects spawned at runtime (`spawn()`, `queueFree()`).
- **Frame memory** (a `BumpAllocator`): scratch memory, reset every frame.
- **Exhaustion** stops with a clear message (budget, usage, scene name), never silent corruption.
- **References:** plain pointers for now. Generation-checked handles once pools make dangling
  pointers a real problem.

## Resources

- Textures are procedural generator functions registered by name:
  `DL_TEXTURE("arrow", 32, 32, generateArrow)`. A generator fills 8bpp palette indices.
  The same function runs on DS and in the editor.
- When a scene loads, each texture it uses is uploaded to VRAM, but only on the screens its
  sprites' `screens` flags allow. Textures are reference-counted and freed on scene change.
- Colour: one shared 256-colour palette per screen, defined by the game; index 0 is transparent.
- Later: 4bpp with 16 palettes of 16 colours, behind the same `TextureRef`.

## DS renderer

Every frame, for each screen:
1. Collect visible `Sprite2D`s whose `screens` include this screen and whose bounding box overlaps
   the screen (in world coordinates).
2. Sort by `z`; OAM order is draw order.
3. Matrices: identity rotation and scale needs none. Otherwise compute the `fx8` matrix and reuse
   an identical one already allocated this frame, else allocate (at most 32).
   Double size is enabled automatically for any sprite with a matrix.
4. Convert world to screen coordinates, including the hardware's wrap-around at the top and left
   edges.
5. Write the `DisplayState`; hide unused entries.
6. Overflow (more than 128 sprites or 32 matrices): drop the excess, or show it unrotated, and
   count it for the debug overlay.

## Platform interface

```cpp
struct DisplayState {                 // what the display hardware should contain this frame
    OamEntry oam[2][128];
    AffineMatrix matrices[2][32];
};
namespace platform {
    void init();
    void pollInput(InputState&);
    TileHandle uploadTiles(Screen, const uint8_t *pixels, Size);
    void freeTiles(Screen, TileHandle);
    void setPalette(Screen, int first, const uint16_t *colors, int count);
    void present(const DisplayState&);   // wait for VBlank, copy to hardware
    const ScreenLayout &screens();       // screen sizes and positions in world space
}
```

The implementation is chosen at link time; there are no virtual calls. `DisplayState` replaces
libnds' own RAM copy of OAM, so there is no extra copying.

## World space

One coordinate system for both screens. Top screen y in [0, 192); gap [192, 192 + G) with
G = 64 by default; bottom screen [192 + G, 384 + G). x in [0, 256) on both.
Screen sizes come from `platform::screens()` and are never hard-coded.
`touchWorld()` converts stylus coordinates. Later: a `Camera2D` per screen.

## Frame pipeline

```
pollInput -> tree.process() -> global transforms -> apply queueFree / changeScene
-> renderer -> DisplayState -> present (VBlank, copy) -> next frame
```

One fixed step per VBlank (59.83 Hz), no `dt`. An overrun repeats the frame (the game slows down,
it doesn't skip ahead). Input is a global snapshot taken once per frame.

## Debug tools

- A budget overlay you can toggle: CPU %, sprites n/128 and matrices n/32 per screen, VRAM used,
  scene memory used, drop counters.
- Assertions in development builds; a crash screen with message, file and line.
- `START_SCENE` and the scene picker.

## Phase 2 and 3: PC host and editor

- **PC host:** `platform/pc` in an SDL3 window. It draws the `DisplayState` by imitating the
  sprite hardware in software and enforces the same limits. Provides AddressSanitizer/UBSan,
  a debugger, unit tests, and data hot reload (edit a scene, the running game reloads it).
  Later: game code as a DLL, reloaded after an incremental build, with a scene restart.
- **Editor:** Dear ImGui (docking branch) on SDL3, linked with the engine and the PC host.
  Canvas with both screens and the gap (drawn by the real renderer), scene tree panel,
  registry-driven inspector, move/rotate/scale handles, collision shape editing, undo/redo,
  **Play here** (PC host) and **Play in melonDS** (build and launch).
- The emulator remains the reference, especially for CPU timing.

## Rules that keep a 3DS port possible

1. Nodes describe what to draw; the renderer decides how.
2. Screen layout is configuration, not constants.
3. Everything below `scene/` can be replaced. A 3DS port adds `render/ctr` (sprites as
   GPU-drawn rectangles via citro2d) and `platform/ctr`; core, scenes, editor and game code
   are reused.

## Roadmap

| Step | Delivers | Done when |
|---|---|---|
| 1a | `Vec2`, `Transform2D`, asserts, `BumpAllocator` | Compile-time tests pass; running out of memory shows the crash screen |
| 1b | `Node` / `Node2D` / `Sprite2D`, `SceneTree`; scenes written in C++ | Demo as a node tree: a parent sprite with a child orbiting it, on both screens |
| 1b+ | Run-time tests on the PC, hardware-free `core/` (own trig table, `intrinsics.h`), `CLAUDE.md` | `tools\test.cmd` passes; the PC build fails if `core/` or `scene/` includes libnds |
| 1c | `platform/nds`, renderer, `DisplayState`, texture registry | No hand-written OAM in the demo; matrix sharing and auto double size visible on the overlay |
| 1d | Registry, properties, binary scenes, converter, `START_SCENE` | Demo scene loaded from JSON |
| 2 | PC host | Same demo in an SDL window; editing the JSON reloads it live |
| 3 | Editor | Visual node placement and editing; both Play buttons work |
| 4 | Collision, `Area2D`, a small test game | Playable on DS |
| later | Code hot reload, `Camera2D`, tilemaps, text, sound, 4bpp, scene instancing, handles | As needed |

## Decisions

| ID | Decision | Notes |
|---|---|---|
| D1 | Nodes in scene memory (bump allocator), pools for runtime spawns, plain pointers for now | Handles when needed |
| D2 | 8bpp, one shared 256-colour palette per screen | 4bpp later behind `TextureRef` |
| D3 | Global transforms computed once after `process()` | Inside `process()` they are one frame old |
| - | Fixed step locked to VBlank, no `dt` | Accumulator catch-up possible later |
| - | Global input snapshot per frame | |
| - | Screen gap G = 64 px | Configurable |
| - | Engine owns the loop | `Game` is temporary until `SceneTree` |
| - | Godot naming: `Node`, `Node2D`, `Sprite2D`, `SceneTree`, `ready`, `process`, `queueFree` | |
| - | Scenes are runtime data (registry + scene memory), not generated C++ | Enables hot reload and loading levels from files |
| - | Platform-neutral core; DS-shaped platform interface; the platform is chosen at link time | |
| - | Editor is bespoke (Dear ImGui + SDL3), not Godot | It links the real engine code |
