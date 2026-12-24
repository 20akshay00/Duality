# duality

duality is a game engine for the Nintendo DS, modelled on [Godot](https://godotengine.org): a node
tree, scenes, signals and an editor, with scripts in C++. The same game also runs on the PC, through
a model of the DS hardware, for debugging.

- **New to duality?** Start with [Getting started](getting-started/index.md), then make a whole
  game in the tutorial [Falling Catch](tutorial/index.md), and a 3D one in
  [Lantern Courtyard](tutorial-3d/index.md).
- **Enemies that chase the player around walls?** The guide
  [Enemies that find their way](guides/navigation.md) sets up navigation in 2D and 3D.
- **Monsters, items and quest progress?** [Monsters, items and flags](guides/game-data.md) keeps a
  game's data in tables and its progress in the save.
- **Characters who talk?** [Conversations](guides/conversations.md) plays an ink story through a
  dialogue box and speech bubbles you copy in and restyle.
- **3D levels that don't look flat?** [3D art that looks good on a DS](guides/baked-3d-art.md) bakes
  the light in Blender and spends the DS's polygons and texture memory on one area.
- **New to the DS?** The [DS onboarding course](onboarding/index.md) explains what the hardware can
  do and what it costs: video memory, sprites, palettes, layers, 3D and sound.
- **What can it do?** The [feature map](features.md) lists every feature with the page that shows it.
- **Looking something up?** The [Reference](reference/index.md) lists every node type, property,
  signal and function.
- **Working on the engine itself?** The [internals](internals/index.md) describe how it is built
  and why.

```{toctree}
:hidden:

getting-started/index
tutorial/index
tutorial-3d/index
guides/navigation
guides/game-data
guides/menus
guides/conversations
guides/baked-3d-art
features
onboarding/index
internals/index
reference/index
```
