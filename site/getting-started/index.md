# Getting started

If you have used Godot, most of duality will look familiar. A game is a tree of nodes saved as
scene files, nodes talk through signals, and an editor shows the tree, the screens and an
inspector. The differences come from the machine: scripts are C++ classes compiled into the ROM,
the DS has two screens, and every number in a game is an integer or fixed point. Before any of
that, you need the tools that turn C++ into a DS program.

## Installing the tools

A DS ROM is built by [BlocksDS](https://blocksds.skylyrac.net), a C++ toolchain for the DS's two
ARM processors. The editor and the PC host (the same game running on your desktop, through a model
of the DS hardware) are built by an ordinary C++20 compiler with [SDL3](https://libsdl.org).

On Windows, install [MSYS2](https://www.msys2.org) at `C:\msys64`, then, inside it, the
[Wonderful toolchain](https://wonderful.asie.pl/docs/getting-started/) and BlocksDS with
`wf-pacman -S blocksds-toolchain`. From the UCRT64 shell add the packages `gcc`, `sdl3`,
`pkgconf` and `clang` (`pacman -S mingw-w64-ucrt-x86_64-gcc` and so on; clang builds the
editor's reference docs). The scripts in duality's `tools/` folder start MSYS2 for you, so you
never open its shell again.

On Linux and macOS, install Wonderful and BlocksDS the same way, under `/opt/wonderful`, plus a
C++20 compiler and GNU make from your package manager. Linux builds SDL3 from duality's own copy,
which needs CMake and the X11, Wayland and sound headers; macOS needs `pkg-config` and SDL3. You call
`make` yourself there, where Windows has `build` and `run`; the repository's README lists the commands.

You also want an emulator to run the ROMs. The editor knows [melonDS](https://melonds.kuribo64.net)
and [DeSmuME](https://desmume.org); tell it where they are under Edit > Editor settings. The list
beside the editor's Play button chooses where Play runs the game.

## Opening the editor

From the duality folder, build the editor and open it on the showcase:

```sh
tools\editor.cmd examples\showcase
```

The first build takes a few minutes. When the window opens, press F5. The editor builds the ROM
and starts it in melonDS, and you should see a neon floor flying towards you on the top screen and
a menu on the bottom one.

The window has four panels around the canvas:

- **Scene** (left) is the node tree of the open scene. Ctrl+A adds a child node, right-click shows
  the rest.
- **Inspector** (right) edits the selected node's properties. Hovering a property name shows what
  it does and its units.
- **FileSystem** lists the project's scenes, scripts, art and sounds; double-click a scene to open it.
- **Output** shows the build's messages and the game's `debug::log` lines.

The canvas in the middle draws the scene with the real engine, both screens of it, so what you see
there is what the DS will show. F1 opens the class reference, the same text as the
[reference pages](../reference/index.md), and Ctrl+Shift+P finds any command by name.

## A first project

There is no "new project" command yet, so start from a copy of a small example.
`examples/course/01-machine` is the smallest. Copy the folder anywhere you like, give it a new
`"name"` in `project.json` (the ROM's file name), and open it with File > Open project.

A project folder holds:

| File | What it is |
|---|---|
| `project.json` | the game's name, title and start scene |
| `scenes/*.scene.json` | the scenes |
| `source/*.h` | the scripts, one class per header |
| `input.json` | the input actions and the buttons that trigger them |
| `Makefile` | two lines that include `duality.mk`; the editor finds duality without it |

A new game opens with an empty scene. Click 2D scene in the Scene panel for its root, add a Label
as a child of it (Ctrl+A), and type some text into its `text` property in the inspector. Press F5:
the editor asks the scene's name, then whether the game starts in it. Your text is on the DS's top
screen. File > New scene (Ctrl+N) makes another.

## A first script

Select the Label, right-click it in the Scene panel and choose Attach script. Name the class
`Wobble`. The editor writes `source/wobble.h`, a class derived from `Label` with an empty
`ready()` and `process()`, and opens it beside the canvas. Fill in `process()`:

```cpp
/// A label that drifts right and wraps around.
class Wobble : public Label
{
    DL_NODE(Wobble, Label)

public:
    /// Pixels per frame.
    fx12 speed = 1;

    void process() override
    {
        position.x += speed;
        if (position.x > 256)
            position.x = 0;
    }
};
```

Press F5 again. Three things here differ from Godot. `process()` takes no `delta`, because the DS
runs at a fixed 59.83 frames a second and a frame is the unit of time. `speed` is an `fx12`, a
fixed point number, because the DS has no hardware for `float` (the course's
[first chapter](../onboarding/machine.md) shows the cost). And `speed` shows up in the inspector, because every public field with a `///` comment is a
property the editor can set.

To run the game on the PC instead, pick PC host in the list beside the Play button. It runs the same
code at the same frame rate, with a debugger and a resource monitor (F4) that shows what the game
uses of each of the DS's limits. With "Restart on save" ticked in the same list, saving a script
rebuilds the running game and restarts it in the scene it was in.

## Where next

The showcase and the other projects in `examples/` show most node types in use; open their scenes
and scripts in the editor. To learn what the DS's hardware allows and what each feature costs,
read the [DS onboarding course](../onboarding/index.md), starting with
[the machine at a glance](../onboarding/machine.md).
