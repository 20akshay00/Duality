# Layers and include rules

The engine's code is a stack of layers. A file may include headers from its own layer or from a
lower one, never from a higher one, so every dependency points down the stack. The top-level
folders under `duality/` are the layers, and `tools/check_layers.py` fails the test run when an
include points up.

## The stack

From the bottom:

| Rank | Layer | What it holds |
|---|---|---|
| 0 | `duality/core/` | fixed-point maths, vectors and geometry, allocators, input actions, asserts and logging |
| 1 | `duality/platform/` | the interface to the console, with a DS implementation (`nds/`) and a PC one (`pc/`) |
| 2 | `duality/render/`, `duality/audio/`, `duality/save/` | drawing, sound and save data, each over the platform |
| 3 | `duality/nodes/` | Node, the type registry, signals, the scene tree, scene files and every node type |
| 4 | files directly in `duality/` | the frame loop (`app.h`) |
| 5 | `duality/asset_pipeline/` | the converters from the files a person edits to the data a ROM holds |
| 6 | `duality/pc_tools/` | the PC host's resource monitor, scene reloading and shape overlay |
| 7 | `editor/` | the editor |
| 8 | `platform/nds/main.cpp`, `platform/pc/main.cpp` | the programs' entry points, which start the frame loop |

Layers on the same rank are siblings and may not include each other. `render/` cannot include
`audio/`, and neither can include `save/`. The same holds for the Wi-Fi link: its message format,
`remote_run/protocol.h`, sits at rank 0 so that the DS side (in `platform/nds/remote/`) and the PC
side can both include it.

Layers 5 to 7 are PC-only and never end up in a ROM. A game sits above `nodes/` and the frame loop.
The check does not scan games, tests, examples or third-party code; by convention a game still never
includes `platform/`.

## Order inside a layer

Inside a layer, subfolders are roles, and some layers give their subfolders an order of their own.
`render/` is ordered `text` -> `textures` -> `2d` -> `3d`, so `textures/` may include `text/`, and
`text/` may include neither. The orders live in the script's `ORDERS` table, which also covers
`core/math` (`scalar` -> `linalg` -> `geometry`), `nodes/2d`, `asset_pipeline/` and the editor's
folders. Where two subfolders do not include each other (`render/2d` and `render/3d`), their order
in the table is arbitrary, and a comment says so.

## What the check enforces

`python tools/check_layers.py` reads every `#include "..."` under `duality/`, `editor/` and
`remote_run/`, resolves it to a file in the repository, and reports three kinds of problem:

- an include into a higher layer, or into a sibling layer
- an include into a later subfolder of a folder listed in `ORDERS`
- a folder that holds more than 25 code files directly

`tools/test.cmd` runs the check with the tests, so a violation fails the test run like a broken
test. The script's `ALLOWED` list can exempt one include path as a known debt; it is empty, and an
entry needs the maintainer's agreement.

A second rule is enforced by the build. `core/` and `nodes/` compile for the PC in the test build,
which has no libnds, so a libnds include outside `platform/nds/` fails to compile.
`core/math/scalar/intrinsics.h` is the one file below `platform/` that checks `__NDS__`, to use the
DS's hardware divider and square root.

## Surveying the graph

The script also draws the include graph, which is quicker than reading files to find out what
depends on what:

```sh
python tools/check_layers.py --graph                 # includes between the layers, with counts
python tools/check_layers.py --graph duality/render  # inside render/, what it uses, who uses it
python tools/check_layers.py --why duality/nodes duality/platform   # the include lines themselves
```

## Decisions

**Folders are layers, and layers are enforced by a script.** A layer rule written only in a
document is broken by the first change made in a hurry, and the next reader cannot tell the rule
from the exceptions. A script that fails the tests keeps the rule true at the cost of one table to
maintain, and the script is 180 lines of Python with no packages, so it runs wherever the tests do.

**An operation joining two concepts lives with the higher one.** The Renderer, which turns the node
tree into what the screens show, is in `nodes/tree/`, because it reads nodes. `render/` receives
plain data from it (a Label hands over its laid-out text), so drawing code compiles and is tested
without a node in sight. Putting the Renderer in `render/` would have made `render/` include
`nodes/`, and every node header would then sit below a layer it depends on.

**The PC platform calls its tooling through hooks.** The resource monitor and scene reloading read
the node tree, so they belong above `nodes/`, but the PC platform's event loop is where F4 and F5
arrive. `platform/pc/pc_tool_hooks.h` declares function pointers that the PC host's `main.cpp` fills
in from `pc_tools/` before the game starts; a pointer left empty does nothing. The cost is one level
of indirection on the PC only. Letting the platform include `pc_tools/` would have put a cycle
through every layer between them.

**Folders split by subsystem.** A folder past 25 code files splits along its subsystems (2D, 3D,
text, physics), so that a change to one subsystem stays inside one folder. Splitting by kind of file
(headers apart from sources, or all nodes apart from all resources) was rejected because a single
change would then touch several folders. The opposite also holds: a file or folder with no users of
its own, no separate test and no layer boundary to protect is merged into its neighbour.

## Folders

- `tools/check_layers.py`: the layer and order tables, the check and the graph
- `tools/test.cmd`, `tools/test.mk`: the test run that calls it
- `duality/platform/pc/pc_tool_hooks.h`: the hooks from the PC platform up to its tooling
- `duality/core/math/scalar/intrinsics.h`: the one platform switch below `platform/`
