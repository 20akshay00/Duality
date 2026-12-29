# Scenes, scene files, instances and the scene stage

A scene is a tree of nodes stored as data. A person or the editor writes it as a JSON
file, `scenes/NAME.scene.json`. The build checks each file against the game's type registry and
compiles it to a compact binary that goes into the ROM. At run time the loader builds the nodes from
that binary in a block of memory reserved for the scene, and a `SceneTree` runs them. The DS never
parses JSON, and the same loader runs on the DS and in the PC host.

## Scene files

A scene file is JSON. It holds a flat list of nodes and,
optionally, a list of signal connections:

```json
{ "nodes": [
    { "name": "Demo", "type": "Demo" },
    { "name": "Sun",  "type": "Sprite2D", "parent": ".",
      "props": { "texture": "arrow", "position": [128, 96] } },
    { "name": "Moon", "type": "Sprite2D", "parent": "Sun",
      "props": { "scale": [0.5, 0.5], "zIndex": 1 } } ],
  "connections": [
    { "from": "Sun", "signal": "clicked", "to": ".", "method": "onSunClicked" } ] }
```

The first node is the root. Every other node names its parent by a path from the root (`"."` is the
root itself), and a parent comes before its children. A node lists only the properties that differ
from their defaults. Values are written the way a person thinks of them: angles in degrees, enums by
value name, colours as `"#rrggbb"`, and textures, fonts, sounds and other scenes by name. Optional
settings before `"nodes"` give the scene's layout, its screen, its screen plan and its VRAM recipe.

Every tool writes a scene file in one canonical layout (`dlscene --format`): one node per line, keys
in a fixed order, long lines broken at fixed places. Comments and single blank lines between nodes
survive a rewrite. Two tools that save the same data therefore write the same text, and a diff shows
only real changes.

## The converter

`dlscene` turns scene files into binaries. The build compiles it for the PC from the engine's
platform-neutral code plus the game's own sources, so it holds exactly the registry the game will
have: the game's node types, properties, enums and signals. It also receives the names of the game's
textures, fonts, sounds, tile maps and scenes.

The converter checks every value against that registry and reports every problem in a file, not only
the first, as `file: node.property: message`, with the closest valid name for a misspelling. It
checks `NodeRef` paths, connection signatures, and that `START_SCENE` names a scene that exists. Any
error fails the build. It also adds up each scene's 3D work and textures, instances included, and
fails a scene whose textures do not fit its VRAM recipe.

Names become 32-bit FNV-1a hashes of the name, the same IDs the registry computes at compile time.
Numbers become fixed point. The converter writes every scene as a byte array into one generated file,
`build/scenes.cpp`, rewritten only when its content changes, and each array registers itself with
`DL_SCENE(name, bytes)`. `scenes::find("level1")` returns it at run time. The converter also writes
`build/registry.json`, which the editor reads.

## The binary format

`nodes/io/scene_format.h` defines the format, at version 9:

1. A 48-byte header: the magic `DLSC`, the version, the node count, the size of the string block,
   the layout and default screen, the screen plan and the VRAM recipe.
2. The strings: node names, `NodeRef` paths and `String` values, each ending in a zero byte.
3. One record per node, parents before children: the type ID, the parent's record index, the name's
   offset into the strings, and the properties as `{ID, size, value}`.
4. The connections, each `{from record, signal ID, to record, method ID}`.
5. The group memberships, each `{record, group ID}`.

Fields are packed without padding and read with `memcpy`. An ARM9 32-bit load from an address that
is not a multiple of 4 does not fault; it returns the word with its bytes rotated, so a cast pointer
would read wrong values without any error. Every value has a fixed size per property type (a `Vector2`
is 8 bytes, a `Bool` 1), except point lists, which carry their own count.

Node names and paths point into the string block and are never copied. The scene's bytes must
therefore outlive its nodes, which arrays in the ROM do.

## Instances

A node with `"instance"` in place of `"type"` places another scene here:

```json
{ "name": "Coin1", "instance": "coin", "parent": ".",
  "props": { "position": [40, 80] },
  "overrides": { "Sprite": { "frame": 2 } } }
```

`"props"` apply to the instance's root and `"overrides"` to its other nodes, by path. When the first
node of a file is an instance, the file extends that scene. Later
nodes, `NodeRef`s and connections may name nodes inside an instance (`"Coin1/Sprite"`). A scene that
contains itself, directly or through others, is an error.

The converter resolves instances completely. It copies the instanced scene's nodes and connections
into the file being converted, so the binary format has no notion of an instance and the loader sees
ordinary nodes.

## Loading

`loadScene` (`nodes/io/scene_loader.h`) builds a scene in three passes:

1. **Check.** Read every record and look up its type and properties in the registry. Check each
   value's size, each enum value, each texture, and the parent order, and add up the memory the nodes
   need, with their alignment. Any problem, including too little scene memory, stops the game with
   the scene and the node named, before any node is constructed.
2. **Build.** Construct each node in scene memory through the registry, name it, set its properties
   through their setters, and add it to its parent.
3. **Resolve.** Fill every `NodeRef` now that the whole tree exists, then make the scene's signal
   connections.

The result is a detached tree. `SceneTree::loadScene` lays out the screens for the scene's plan,
makes the root the tree's root, computes global transforms, and lets the root enter the tree, which
runs every `onEnterTree()` and `ready()`.

Scene memory is a bump allocator: 64 KB by default, about 650 `Sprite2D`s, which a game changes with
`DL_SCENE_MEMORY`. The size check runs at load time because node sizes differ between the DS and the
PC (a `Sprite2D` is 100 bytes on the DS and 144 on the PC), so a build-time check would have to know
the target.

## Unloading and changing scenes

Unloading reverses loading. The root leaves the tree (`onExitTree()`, children first, so sprites
release their textures), destructors run in reverse construction order, and the scene memory is
reset in one step. A node's memory is never freed individually.

`tree()->changeScene("level2")` only records the request, with an optional transition. The app loop
applies it at the end of the frame, when no node code is running, so a node can ask for a scene change
from its own `process()` without destroying itself mid-call. With a transition, the change waits until
the transition's closing half covers the screen, loads the new scene, and opens again.

## Spawning at run time

`ScenePool<T>` creates instances of a scene while the game runs:

```cpp
ScenePool<Fruit> fruit; // a Scene property: the Inspector chooses the scene
void process() override { Fruit *f = fruit.spawn(*this); }
```

The first `spawn` sets the pool up: it runs the loader's check pass once and checks that the scene's root is
a `Fruit`. `init(*this)` in `ready()` does the same earlier, so a wrong scene is reported as the level loads,
and `init(*this, scene)` takes a scene the code chooses. A pool without `init` belongs to the tree of its
first spawn's parent, so one that spawns into the other screen's scene needs it.

Every `spawn` loads the scene into a free slot with the ordinary loader, skipping the check, and adds it to
the parent.
When no slot is free, the pool takes more from the owner's scene memory, about 1 KB at a time and at
least one slot. `queueFree()` on an instance's root returns its slot to the pool at the end of the
frame. The pool keeps its slots until the scene that holds it unloads. A pool inside a pooled
instance is not supported.

`init(*this, 12)` takes exactly twelve slots at once and never more, so any spawn within
the twelve has its memory.

`full()` says whether the next `spawn` would fail, because a pool with a capacity has reached it or
because scene memory has no room for another slot. A game asks it before spawning something it can do
without. Spawning from a full pool stops the game, and the message names the scene and its capacity,
or lists every pool of the tree with its live instances when scene memory ran out.

## The scene stage

The DS has two 2D engines, main and sub, and a register bit decides which screen each drives. The
game runs one `SceneTree` per engine, held by a `SceneStage`. Each tree has its own physics, cameras,
GUI focus and pools.

A scene file's `"layout"` says how much of the DS the scene takes:

- **Dual** (the default) covers both screens with one world, the bottom screen starting at world y
  256. It fills the main engine's tree and empties the other.
- **Single** covers one screen with its own world starting at (0, 0). It fills the tree of the engine
  that drives the screen it is loaded on, and the other screen's scene keeps running undisturbed.
  Its nodes' `screens` property is set to its engine as they enter.

`app::stage().changeScene("inventory", Screen::Bottom)` loads a Single scene on one screen, and a
node's `tree()->changeScene` replaces the scene on its own screen. `moveScene` and `swapScreens` flip
which engine drives which screen. Each tree keeps its engine, so no texture or tile is uploaded again.

The engine has two separate types for this. `Engine` (Main, Sub) indexes everything below the stage:
display state, the renderer, VRAM, palettes and screen effects. `Screen` (Top, Bottom) is a physical
screen, and only the stage's API, scene files' `"screen"` and the stylus use it. `engineOn(screen)`
maps one to the other. The stage alone decides what concerns both trees: which tree a scene goes to,
emptying the other, resetting effects, the VRAM recipe, and muting input during a transition. The
stylus goes to the tree on the bottom screen, and one focused control spans both trees.

The two trees share one block of scene memory, the main tree allocating from its start and the sub
tree from its end, and one block of frame memory. The second tree costs about 8 KB, mostly its
physics server and queues.

## Decisions

**Scenes are data loaded at run time.** Scenes are binaries that the loader turns into nodes through
the registry, on the DS as on the PC. Only the current scene's nodes occupy RAM, the PC host can
reload a changed scene file without rebuilding, and the editor's preview uses the same loader.
Generating C++ code per scene was rejected because every changed scene would need a rebuild, and
levels could not be loaded from files.

**JSON for people, a binary for the DS.** The scene file is text a person can read, diff and merge,
and the DS reads only fixed-size integers. Parsing JSON on the DS was rejected because it would put a
parser and every property name into the ROM and cost time at every load. The converter's registry is
a complete schema, so the file does not carry value types as Godot's `.tscn` does.

**Check everything before constructing anything.** A broken scene stops with a message naming the
scene and node, and never leaves a half-built tree. The cost is reading every record twice per load,
which `ScenePool` avoids by checking once.

**A pool grows unless it is given a capacity.** A script rarely knows its peak count in advance, and a
guess is either too small, which stops the game, or too large, which wastes scene memory. A growing
pool ends up with the slots its real peak needed, and at most about 1 KB unused. The cost is that
running out of memory shows at a spawn during play, where a fixed pool that does not fit shows as the
scene loads. Requiring a capacity was rejected because it put that guess into every script, and a
script that wants the guarantee can still give one.

**Instances are flattened by the converter.** The loader stays a single loop over records, and the
DS spends nothing on resolving instances. Keeping instances in the binary was rejected because the
loader would have to find and load other scenes while loading one, for scenes that are fixed at build
time anyway. The cost is ROM size, as a scene instanced ten times is stored ten times.

**A tree per screen.** Each screen's scene gets its own physics, cameras, focus and pools, and an
inventory below can open and close while the level above keeps running. One tree with a root per
screen was rejected because physics, cameras, GUI and pools would each have to be split by screen
inside. Shared state that belongs to neither screen has no home yet.

## Folders

- `duality/nodes/io/`: `SceneData` and `DL_SCENE`, the binary format, the loader
- `duality/nodes/tree/scene_tree.*`, `scene_stage.*`, `scene_pool.*`: running scenes, the two trees, spawning
- `duality/asset_pipeline/scenes/`: the scene file and its canonical layout, the converter, the budgets
- `tools/dlscene/`: the converter program, built per game
