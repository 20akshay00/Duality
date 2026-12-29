# Decisions that span several subsystems

The decisions on this page shape more than one subsystem. Each subsystem's own decisions are at the
end of its page. Duality is an engine for the DS alone, with Godot's model of nodes and scenes, and
everything the hardware limits stays visible to the person making the game. Shaders, a scripting
language, and being a general cross-platform engine are outside its scope.

## Godot's model and names

Nodes, scenes, `ready()`, `process()`, `queueFree()`, signals, tweens and the names of the node
types (`Node2D`, `Sprite2D`, `SceneTree`) follow Godot, as do the 3D units, axes and Euler order.
A person who knows Godot can read a duality game, and Godot's documentation explains most concepts.
The cost is that duality must say clearly wherever the DS makes it differ, such as the two
trees of the scene stage or the fixed step without `dt`. See [nodes](nodes.md) and
[scenes](scenes.md).

## Scripts in C++

A game's scripts are C++ classes, one header each, and the build writes their registration. They
run at native speed and use the engine's types directly. A spike ran Lua in a DS build: the same
logic for 64 nodes took 3.9 ms a frame with an allocation-free API and 44 µs in C++, about 100 times
more per node, and Lua's allocations conflict with the rule against heap use during gameplay. Nim,
which compiles to C++, ran a whole game at C++ speed and stays on its branch as the fallback if C++
feels too heavy. The cost of C++ is a compile for every change of a script. See [nodes](nodes.md).

## A DS-shaped platform, chosen at link time

`platform/platform.h` declares what the engine needs from the hardware, in the DS's own terms:
sprite tiles, palette slots, background layers, a geometry command list, VBlank. The DS and the PC
host each implement it, and the build links exactly one, so every call is a plain function call.
The interface is not a generic graphics API, since duality targets the DS alone and keeps its limits
visible. The PC host pays for that by modelling the DS's hardware in software. See [the PC host](pc-host.md).

## No heap during gameplay

Every size the engine needs is reserved at start: scene memory, frame memory, pools for spawned
scenes, fixed tables for tweens, signal connections and groups. When one is full, the engine panics
with names and numbers. Each budget is visible: the resource monitor shows it against its
capacity, and the build checks a scene's cost against it. The cost
is that a game must size its limits, and a game that outgrows one stops with a panic instead of
slowing down. See [the asset pipeline and memory](assets-and-memory.md).

## Fixed point everywhere

All gameplay maths uses fixed-point types (`fx12`, 12 fractional bits), and trigonometry comes from
tables built at compile time. The ARM9 has no floating-point unit, so `float` would be emulated in
software: moving a point through a 3x4 matrix takes 875 cycles with `float` and 279 with `fx12` (91
in `DL_HOT` code), measured on a DSi by `hardware_probes/float_cost`. Integer maths also gives the
same bits on the DS and the PC, which makes PC tests exact predictions of the DS. The cost is range
and precision: a game must keep its values inside the type's range, and rotations are good to about
0.1 %. See [testing](testing.md).

## Servers read the nodes

The passes that draw, test overlaps and route GUI input walk the tree and read the node types' own
fields each frame, so `nodes/servers/` sits above the node types. Godot's servers sit below its
scene layer, and each node pushes its state into its server through a handle, so the server can run
on another thread or be swapped. That push keeps a second copy of every body's and sprite's state,
which the DS's RAM cannot spare, and duality needs neither threads nor swappable servers. The cost
is that `nodes/` has no strict order between its subfolders. See [layers](layers.md).

## One tree per screen

Each screen's scene runs in its own `SceneTree` with its own physics, cameras, focus and pools, and
a `SceneStage` holds the two. Below the stage, code speaks of `Engine` (Main, Sub), the DS's two
2D engines. Only the stage's interface, scene files and the stylus speak of `Screen` (Top, Bottom),
because the engines can trade screens with one register bit. One tree with a root per screen was
rejected because physics, cameras, GUI and pools would each be split by screen inside. See
[scenes](scenes.md).

## Scenes are data

Scene files are converted into a compact binary at build time and loaded by the engine's loader at
run time. Generating C++ from them was rejected because data can be reloaded while the game runs,
in the PC host and in the editor, without a compile. The DS never parses JSON, since all checking
and conversion happens on the PC. See [scenes](scenes.md) and
[the asset pipeline and memory](assets-and-memory.md).

## Tooling costs the DS nothing

What only the tools need lives on the PC side: the resource monitor's books, the record of which
node owns which sprite, the effect log, scene reloading and the editor's preview. The PC host hands
the engine a record to fill, which is a null pointer on the DS, and the linker drops the rest from
a ROM. A ROM therefore spends no RAM or time on development tools. See [the PC host](pc-host.md).

## A bespoke editor

The editor is duality's own program, written with Dear ImGui and SDL3, and it links the engine.
Using Godot's editor was rejected in favour of an editor that links the real engine code, so its
preview is the engine's own picture on the DS's two screens. See [the editor](editor.md).

## Room for a 3DS port

Three rules keep a native Nintendo 3DS port possible. Nodes describe what to draw, and the renderer
decides how. The screen layout comes from configuration. Everything below `nodes/` can be
replaced, so a port adds its own platform and renderer folders, and the core, scenes, editor and
game code are reused.

## Third-party code

Well-known libraries (Maxmod, inkcpp, Dear ImGui, nlohmann JSON, LodePNG and others) are vendored
in `third_party/NAME/` with their licence and a README that gives the version, source, hash and local
changes, and they are credited in CREDITS.md. Projects that were only read for ideas are never
copied from. Duality's own code implements the idea, and CREDITS.md names the project under
"Referenced" with what was taken and how it was adapted.
