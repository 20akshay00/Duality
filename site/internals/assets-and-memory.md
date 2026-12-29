# The asset pipeline and memory

A game folder holds files a person edits: PNG and Aseprite art, recordings and modules, Tiled maps,
glTF models, fonts, ink stories, a strings table and scene files. The DS reads none of these formats.
At build time, converters on the PC turn each kind into what the engine loads directly, either C++
source compiled into the program or files packed into the ROM. At run time the engine takes all its
working memory from fixed blocks sized at build time, and never from the heap during gameplay.

## The build

`duality.mk` builds a game. A game's `Makefile` is two lines that include it, and `project.json`
holds the game's settings, which `dlproject` turns into `build/project.mk`. The game has no `main()`.
The engine's `main()` loads the start scene.

The engine's objects are compiled once per platform and set of compiler flags into
`duality/build/engine/`, and every game links against them. The engine is linked as object files
rather than a static library, because a linker drops unreferenced members of a static library, and
a node type that only registers itself would vanish from the registry without an error.

Before compiling the game, the build makes `dlscene`, the PC program that holds every converter. It
is linked from the engine's platform-neutral code and the game's own sources, so it carries the
game's exact type registry. The build then runs it once per kind of asset. Each run keeps a list of
the files and arguments it read (`build/art.inputs`) and a stamp, and reruns only when a file in its
folders is added, removed, renamed or newer than the stamp. A build with nothing changed therefore
runs no converter.

## From source files to the ROM

Each converter lives in its own folder of `duality/asset_pipeline/`:

| Source | Converter | Output |
|---|---|---|
| `art/`: PNG, Aseprite | `art/` | `build/art.cpp`: pixels in tile order, palettes, frames |
| `sounds/`: WAV, Ogg, MP3, modules | `sound/` | `build/sound.cpp` and the soundbank; long recordings as streams |
| `maps/`: Tiled | `maps/` | `build/maps.cpp`; a large map's chunks as a file |
| `models/`: glTF, materials, effects | `models/` | `build/models.cpp`, `materials.cpp`, `effects.cpp` |
| fonts | `fonts/` | `build/fonts.cpp` |
| `scenes/*.scene.json` | `scenes/` | `build/scenes.cpp`, `keyframes.cpp`, `registry.json` |
| `dialogue/*.ink` | inklecate, then `dlstory` | one file per story |
| `strings.csv` | `strings/` | one file per language |
| `data/*.json` | `tables/` | `tables.h` and `tables.cpp` |

A converter checks its input and fails the build with the file and the problem named. The art,
sound, map and model converters also write each asset's cost beside their output (`NAME.costs.json`),
so the scene run can add up a scene's 3D textures and polygons, instances included, without
converting art or models again.

Most assets end up as constant arrays in generated `.cpp` files that are compiled into the program.
On the DS the loader copies the whole program into main RAM at start, so these assets occupy RAM for
the whole run, and an upload to VRAM is a plain copy from there. The program must fit the DS's 4 MB
of main RAM, and the linker reports it when it does not. A game built for the DSi may use 15.5 MB.
Its generated data is compiled into files named `*.twl.*`, which BlocksDS places in the DSi's own
part of the ROM, loaded above 4 MB.

Assets that are read in pieces while the game runs go into the ROM's file system instead (NitroFS,
written to `build/nitrofs/`): streamed music, large maps' chunks, compiled stories and the strings of
each language. `ndstool` packs that folder after the program. On the PC host the same functions read
`build/nitrofs/` from the game's folder.

A game's own files travel the same way. The build copies the project's `files/` folder to
`build/nitrofs/files/` without looking into it, and scripts read it with `rom::read`, `rom::size` and
`rom::listFolder` (`duality/platform/rom.h`). The copy has its own subfolder, so a game's `sounds/` folder
in `files/` cannot collide with the engine's. Each call opens and closes its file and takes none of the
four files the engine may hold open (`platform::ROM_FILES`), because a scene with streamed music, a
large map and a story could use them all and make a game's read fail. Measured in melonDS, a call that
reads 64 bytes takes 1.3 ms and one that reads 4 KB takes 2.1 ms, of which about 1.1 ms is opening the
file.

The PC host compares every part of the path with the names on disk, capitals included. Windows and macOS
would otherwise open `Map.txt` as `map.txt`, and the mistake would show only on the DS.

## Textures and VRAM

A `Texture` is a name, a size and a pixel source: data from the art converter, or a function that
draws the pixels at upload. A `Sprite2D` acquires its texture on each screen it draws on as it enters
the tree, and releases it as it leaves. Textures are reference-counted per screen: the first user
uploads the pixels and takes a palette slot, and the last one frees both. Loading a scene is
therefore where uploads happen, with no separate preload list, and unloading frees all of the scene's
video memory.

## Memory at run time

The engine allocates nothing from the heap during gameplay. Every object belongs to a block whose size
is fixed when the game is built, and running out of one stops the game with the block's name, the
bytes requested and the bytes in use, never with silent corruption.

- **Scene memory**, 64 KB by default, holds every node of the current scenes. It is a bump
  allocator: an allocation advances a pointer, individual objects are never freed, and the whole
  block is reset when its scene unloads. The two screens' trees share one block from its two ends.
- **Frame memory**, 16 KB by default, is scratch space reset every frame. The tree's
  per-frame list of nodes lives there.
- **Pools** hold objects with their own lifetimes. A `ScenePool` takes its slots from scene memory as
  spawns need them, or a fixed number at once ([scenes](scenes.md#spawning-at-run-time)); tweens, signal connections, coroutines, group memberships and cameras each have a fixed pool.

Every size the engine reserves is a macro in `core/memory/engine_limits.h` with a default.
A game changes them in `project.json`'s `"limits"`, which the editor shows under Project Settings,
Engine limits, with each one's cost in RAM and the hardware's own limits beside them. The build passes
them as compiler definitions. `dllimits` lists the engine sources that name a changed limit or include a header
that does, and the game compiles those into a folder of its own. It shares every other engine object with the
other games, so changing a limit recompiles between 1 and about 50 files of each kind of build. A source
missing from the list would disagree with the game about a class's size and corrupt memory, so
`tools/check_limit_reach.sh` compares the list with what the compilers' preprocessors see.
Every panic at a limit names the setting to raise.

Three blocks are in a ROM only when the game has something for them, because the converters write them into the
generated code: the ring of streamed music (32 KB, `sound.cpp`), the chunks of large maps (64 KB, `maps.cpp`), and the
pixels of imported bitmaps (`art.cpp`, 64 KB for one bitmap and 128 KB for more). Each is handed to the engine by a
global object, such as `MapChunkMemory` in `render/2d/map_chunk_cache.h`.

The ARM9's stack is 16 KB in fast on-chip memory (DTCM). Three limits sit on the stack, and the editor
counts their cost against it.

## Decisions

**A game's limits recompile only the files they reach.** Limits are compiler definitions because several set
the size of a class or an array on the stack. A full copy of the engine for each game with its own limits was
simpler and safe, but one changed number recompiled every file. Handing the engine its pools at run time was
rejected because those limits can't move there, and each pool that did would cost a pointer and a size read
on the DS.

**Converters run on the PC, at build time.** The DS spends no time decoding PNG, parsing JSON or
resampling sound, and the ROM holds no decoder for any of those formats. Loading source formats on the
DS was rejected because each decoder would cost ROM, RAM and load time, and a bad file would be found
by a player instead of the build.

**Assets compiled into the program.** A texture is an array in RAM, and uploading it is one copy with
no file access or allocation. The cost is RAM: every asset of the game is resident for the whole run,
which caps a DS game's program and assets at 4 MB together. Only assets read in pieces (streams, map
chunks, stories, strings) use the ROM's files. Loading art per scene from the ROM's files would lift
the cap, and is not built.

**Fixed blocks instead of the heap.** A scene's nodes are created together and discarded together, so
unloading a scene runs their destructors and resets one block, and a node a script forgot to free
cannot outlive its scene. A scene that does not fit stops the game as it loads. A script that spawns
without end stops when scene memory is full, with every pool's live count in the message, or at its
pool's capacity if it has one. `used()` against `capacity()` is an exact budget the resource monitor
can show. Allocating each node from the heap was rejected because a runaway script would go on until
some unrelated allocation failed, far from the cause. The heap would waste less memory, since a pool
keeps the slots of its peak count even when few instances are alive. Fragmentation is a minor reason
at this size: 64 KB of nodes would rarely fragment a heap with hundreds of kilobytes free, and it
matters only to a game that nearly fills main RAM. A limit a game meets stops it until the setting is
raised.

**Limits are compile-time constants.** The pools stay static arrays, so the DS pays no indirection
and no allocation at start. Sizing them at run time from `project.json` was rejected for that cost.
The price is a rebuild of the engine's objects for a game that changes a limit.

## Folders

- `duality/asset_pipeline/`: the files a person edits and their converters, one folder per kind
- `tools/dlscene/`, `tools/dlproject/`, `tools/dlstory/`: the programs the build runs
- `duality.mk`: the build, the converter runs and their inputs
- `duality/core/memory/`: the bump allocator, the pools and `engine_limits.h`
- `duality/render/textures/`: textures, their uploads and palette slots
