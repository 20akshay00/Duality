# A Nintendo DS game made with duality

duality is a 2D and 3D engine for the Nintendo DS with an editor. Games are C++ scripts and JSON scenes. Its
nodes, scenes and signals resemble Godot's, but it is a separate engine: **look a name up before using it, and
don't assume a Godot function exists.**

## Finding things

The engine is in its own folder, called ENGINE here. On Windows its path is in
`%APPDATA%\duality\editor\engine_folder.txt`, unless `DUALITY_ENGINE` is set. Elsewhere it is the `DUALITY`
given to make. Read it, and don't change it from a game.

- **Every node type and function**: `ENGINE/reference/index.md`, one line each, then one short file per type.
  Read the index before writing anything, and open only the files you need. They hold all of a header's
  documentation in about half its length. If there is no `reference/`, search the headers in
  `ENGINE/duality/nodes/`, where every member has a `///` comment.
- Coming from Godot, name by name: `ENGINE/site/getting-started/from-godot.md`
- How-to guides (menus, saving, sound, navigation, data): `ENGINE/site/guides/`
- A small complete game: `ENGINE/tutorials/falling_catch/`. Many features, one per scene:
  `ENGINE/examples/showcase/`

## The game's files

| Path | Holds |
|---|---|
| `project.json` | title, `startScene` (needed once there are several scenes), collision layer names |
| `input.json` | actions and their buttons |
| `source/*.h` | scripts, one class per header |
| `scenes/NAME.scene.json` | scenes |
| `art/` | `.png` and `.aseprite`, named in scenes by path without extension: `"characters/robot"` |
| `sounds/`, `fonts/`, `maps/`, `models/`, `data/` | sounds, fonts, Tiled maps, 3D models, data tables |
| `build/` | generated: never edit or commit it |

There is no `main()`, and scripts need no registration.

## Use what is there

Write your own version of something only when the engine's doesn't fit. Besides the node types:

| For | Use |
|---|---|
| things that come and go (shots, enemies, pickups) | `ScenePool`, `duality/nodes/tree/scene_pool.h` |
| remembering a node that may be freed (a target) | `WeakNodeRef`, `duality/nodes/object/weak_node_ref.h` |
| clamping, easing towards a value, angles, distances | `clamp`, `moveToward`, `lerp`, `remap`, `rotateToward` (`reference/maths-functions.md`); `Vector2`'s and `Vector3`'s methods |
| lines crossing, nearest points, point in polygon, a touch on the ground | `reference/geometry2d.md`, `reference/geometry3d.md` |
| delays and repeats, movement and fades | `Timer`, `createTween()` |
| a script with states, steps that wait | `StateMachine`, coroutines (`reference/coroutines.md`) |
| chance, and weighted choices | `duality/core/random.h`; weighted tables, `site/guides/game-data.md` |
| lists of items, enemies or levels | data tables, `site/guides/game-data.md` |
| saving, pausing | `reference/save-data.md`, `reference/pausing.md` |
| title screen, pause menu, options, save slots, dialogue box, inventory | `ENGINE/templates/`: copy the files a view's `template.json` lists, at the same paths |
| checking the game, testing its difficulty | `run replay` and `run step` (below), not test code or logging in the game |

## A script and its scene

```cpp
// source/mouse.h
#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"

/// The mouse on the bottom screen.
class Mouse : public Area2D
{
    DL_NODE(Mouse, Area2D)

public:
    /// How fast it moves, in pixels per frame.
    fx12 speed = 3;
    /// Its picture.
    NodeRef<Sprite2D> sprite;

    void process() override
    {
        if (input::held("move_left"))
            position.x -= speed;
        if (input::held("move_right"))
            position.x += speed;
    }
};
```

```json
{
  "nodes": [
    { "name": "Mouse", "type": "Mouse",
      "props": { "shape": "Rect", "halfSize": [18, 3], "position": [128, 402], "sprite": "Sprite" } },
    { "name": "Sprite", "type": "Sprite2D", "parent": ".", "props": { "texture": "mouse", "screens": "Bottom" } }
  ]
}
```

The first node is the root. Another node's `parent` is its path from the root, and `"."` is the root itself.
A public member with a `///` comment is a property that scenes can set. Signals are connected in a
`"connections"` list after `"nodes"`:
`{ "from": "DropTimer", "signal": "timeout", "to": ".", "method": "dropSomething" }`.

## Rules of the machine

- There is no `delta`. `process()` runs once a frame, 59.83 times a second: speeds are per frame.
- No `float` or `double` in game code. Use `fx12`, with literals such as `1.5_fx`.
- No `new`, `malloc` or growing containers during play. Spawn instances from a `ScenePool`.
- Each screen is 256 x 192. In a scene that covers both, the top screen is y 0 to 191 and the bottom starts
  at y 256. The stylus works on the bottom screen only.
- Each screen shows at most 128 sprites.
- Read input through actions (`input::pressed("jump")`), and write no libnds calls.
- Animate with tweens (`createTween().tweenProperty(...)`), show text with `Label`, and keep a HUD in a
  `CanvasLayer`.

## Building and checking

On Windows, `.\build pc` builds for this computer and `.\build` makes the `.nds` file. Elsewhere they are
`make DUALITY=ENGINE pc` and `make DUALITY=ENGINE`. Scene mistakes stop a build with `file: node: message`.
Build after each small step.

Then look at the game with a replay. It opens no window, runs faster than real time, and can be repeated
exactly:

```
.\run replay --input replays/walk.txt --frames 121 --capture "60,120" build/shot --print .:position
```

This saves both screens as `build/shot-60.png` and `build/shot-120.png`, and prints the property when the
replay ends. `--print` takes a node's path as `parent` does, so `.` is the root. Frames count from 0. The
command builds the game first. Without `run.cmd`, start the program in `build/pc/` from the game's folder
with the same arguments. Exit code 2 means the game panicked, with the reason in the output. Add `--scene
NAME` to start in another scene. `run replay` starts with no saved data and never touches the person's saves;
set `DUALITY_SAVE_DIR` to a folder to test loading a save. An input script holds one instruction a line, and
frame ranges include both ends:

```
0-59     Right
60       A
90-150   A Up
200      touch 128 96
240-250  touch 40 96 -> 200 96
```

A replay's buttons are chosen beforehand. To look first and then choose, **step** the game: it stands still
until a line of JSON on its standard input asks for something, and answers each with a line on its output.

```python
import json, subprocess

game = subprocess.Popen(["cmd", "/c", ".\\run.cmd", "step", "--record", "replays/bot.txt"], text=True,
                        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=open("build/step.log", "w"))

def ask(request, **more):
    game.stdin.write(json.dumps({"ask": request, **more}) + "\n")
    game.stdin.flush()
    return json.loads(game.stdout.readline())  # an empty line: the game ended, see build/step.log

ask("step", frames=60, hold="Right")            # {"frame": 59, "scenes": ["main"]}
ask("nodes", type="Enemy", properties=["position"])
                                                # {"nodes": [{"path": "Bat", "values": {"position": [12, 40]}, ...}]}
ask("node", path="Hud/Score", properties=["text"])
ask("set", path=".", property="position", value=[128, 40], properties=[])
ask("capture", path="build/look")               # build/look.png
game.stdin.close()                              # quits, and writes the recording
```

`hold` takes what an input script line holds. `--record` saves what was played as an input script, so a run
that finds a bug becomes a replay; what `set` changed isn't in it. A mistake is answered with `{"error": ...}`.
Without `run.cmd`, start the program in `build/pc/` with `--step`. All the requests are described in
`ENGINE/duality/pc_tools/step_session.h` and `remote_messages.h` beside it.

Open the pictures before saying that something looks right. A replay can't show how fast a real DS runs the
game or whether its controls feel good, so ask the person to try those on a DS or in melonDS.

The editor may have the same scenes open. Ask before editing a scene the person is working on.
