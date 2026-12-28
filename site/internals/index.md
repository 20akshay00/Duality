# Internals

duality is built in layers, and each layer includes only the ones below it. The core holds maths,
memory and input. The platform layer hides the differences between the DS and the PC. Rendering,
audio and save data sit on top of it, and the node tree sits on top of those. The editor and the
asset pipeline run only on the PC and never end up in a ROM.

These pages describe the design as it stands, the reasons behind it, and the alternatives that were
rejected. They are written for people changing the engine. People writing games should start with
the [getting started](../getting-started/index.md) guide instead. How to set up, test and send a change is in
[CONTRIBUTING.md](https://github.com/20akshay00/Duality/blob/main/CONTRIBUTING.md).

## The core of the engine

- [Layers and include rules](layers.md), and how `tools/check_layers.py` enforces them
- [Nodes, the type registry, properties and signals](nodes.md)
- [Scenes, scene files, instances and the scene stage](scenes.md)
- [The frame](frame.md), from input through `process()` and physics to VBlank
- [The asset pipeline and memory](assets-and-memory.md), from source files to what the ROM holds
- [Decisions that span several subsystems](decisions.md)

## Pictures and sound

- [2D rendering](rendering-2d.md): the screen plan, VRAM recipes, sprites, backgrounds and the compositor
- [3D rendering](rendering-3d.md)
- [Sound and streamed music](sound.md)

## What games are made of

- [Physics, collision and navigation](physics.md)
- [Gameplay helpers](gameplay-helpers.md): timers, coroutines, keyframe animations, state machines, paths and 2D particles
- [GUI and input](gui-and-input.md): controls, focus, lists, gestures and input actions
- [Text, dialogue and localization](text-and-dialogue.md)
- [Game data and saves](game-data.md): items, data tables, flags and save data

## Tools

- [The editor](editor.md): the document, commands and the live preview
- [The PC host and its models of the DS hardware](pc-host.md)
- [Testing, measuring and the hardware rules](testing.md)
- [Releases](releases.md): Linux builds, toolchain packages and crash reports

```{toctree}
:hidden:

layers
nodes
scenes
frame
assets-and-memory
decisions
rendering-2d
rendering-3d
sound
physics
gameplay-helpers
gui-and-input
text-and-dialogue
game-data
editor
pc-host
testing
releases
```
