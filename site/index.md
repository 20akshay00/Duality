# duality

duality is an engine and editor for making Nintendo DS games. You build a game from scenes in the
editor, write its scripts in C++, and press Play to run it on an emulator, on a real console, or on
your PC. If you know Godot, start with
[what's the same and what isn't](getting-started/from-godot.md).

![Falling Catch: a cat pushes crockery off a shelf on the top screen, and a mouse with a cushion waits on the bottom one](tutorial/images/playing.png){.ds-screens}
![Lantern Courtyard: a 3D courtyard at night on the top screen, a lantern button on the bottom one](tutorial-3d/images/playing.png){.ds-screens}

These are games you make in the tutorials, Falling Catch in 2D and Lantern Courtyard in 3D.

## Where to start

**Make a game.** [Install duality](getting-started/install.md), read the [key concepts](getting-started/key-concepts.md) and
make [your first scene](getting-started/index.md). Then build
[Falling Catch](tutorial/index.md), a whole 2D game in five short chapters. For a level wider than the
screen, with a character who runs and jumps, go on to [Toy Theatre](tutorial-scrolling/index.md).

**Learn how the DS works.** [The DS course](onboarding/index.md) explains the two screens, video memory,
sprites, 3D and sound, with demonstrations you can try on the page.

**Look something up.** [What duality can do](features.md) lists every feature and where it is explained.
The [class reference](reference/index.md) has every node, property, signal and function.

To work on the engine itself, read the [internals](internals/index.md) and
[CONTRIBUTING.md](https://github.com/20akshay00/Duality/blob/main/CONTRIBUTING.md).

```{toctree}
:hidden:
:caption: Get started

features
getting-started/install
getting-started/key-concepts
getting-started/index
getting-started/from-godot
getting-started/troubleshooting
```

```{toctree}
:hidden:
:caption: Tutorials

Your first 2D game: Falling Catch <tutorial/index>
A scrolling platformer: Toy Theatre <tutorial-scrolling/index>
Your first 3D game: Lantern Courtyard <tutorial-3d/index>
```

```{toctree}
:hidden:
:caption: Guides

guides/navigation
guides/game-data
guides/timing
guides/art
guides/top-down
guides/sound
guides/saving
guides/menus-and-touch
guides/menus
guides/conversations
guides/baked-3d-art
guides/dsi
guides/sharing
guides/coding-agents
```

```{toctree}
:hidden:
:caption: How the DS works

The DS course <onboarding/index>
onboarding/numbers
onboarding/glossary
```

```{toctree}
:hidden:
:caption: Reference

Class reference <reference/index>
```

```{toctree}
:hidden:
:caption: Contributing

internals/index
widget-kit
```
