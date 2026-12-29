# Engine limits without a second engine

Before this plan, a game that set its own engine limits in `project.json` compiled a full copy of the engine for each kind of
build: the converter (278 files), the PC host (322), and the ROM (230). The plan makes that copy small.

## Status

Option A was agreed and built on 2026-12-30. `tools/dllimits` lists the files, and `duality.mk` compiles them
into a second folder. The check differs from the one proposed below: `tools/check_limit_reach.sh` runs the
compilers' preprocessors on every engine source and looks for limits that `dllimits` missed, which takes
about a minute.

The design as it stands is in `site/internals/assets-and-memory.md`. The rest of this page is the proposal.

## What a limit reaches

`duality.mk` passes each limit as a compiler flag, and the folder of compiled engine files is named by a hash of
the flags. One changed limit therefore names an empty folder.

The table counts the compiled files that include a file using the limit. It was worked out from the compiler's
dependency files on 2026-12-29.

| Limit | Converter, of 278 | PC host, of 322 | ROM, of 230 |
|---|---|---|---|
| Stories, tweens, signal connections, coroutines | 2 | 2 to 3 | 1 |
| Scene memory, frame memory, 3D command list, particles | 7 | 16 | 7 |
| Labels, backgrounds, sprites considered | 8 | 17 | 8 |
| Cameras, nodes freed per frame, tile layers | 38 | 47 | 37 |
| Overlapping pairs (the widest) | 41 | 50 | 39 |

A changed limit needs between 1 and 50 files compiled again, where today it needs all of them.

## The danger

Some limits set the size of a class, such as the text inside a `Label`. Two files compiled with different values
then disagree about where its members are, and the game corrupts memory with no message. Any design has to
compile every file that a changed limit reaches.

## Options

### A. Only the files a limit reaches (recommended)

The default engine folder stays shared by every game. A game with its own limits gets a second folder holding
only the files its limits reach, and links the rest from the shared one. `duality.mk` needs the list of those
files before it compiles, so a script works it out from the source: the files that name a changed macro, and
everything that includes them. The build stops if `engine_limits.h` has a limit the script can't place.

The script's answer can be checked. A test compiles the engine both ways for each limit and compares the
object files that the script calls unaffected, which must be identical. That test is slow, so it runs before
a release and not with every test run.

The first build of a game with its own limits still compiles the shared engine if no other game has. Changing
a limit afterwards takes seconds.

### B. Limits as data

The generated code reserves the pools and hands them to the engine, as it does already for streamed music and
map chunks. The engine is then compiled once for every game. Limits that size a class (the label length) or
an array on the stack can't move this way, so they would still need option A or today's copies. Each pool that
moves costs a pointer and a size read at run time, which would have to be measured on a DS in the renderer and
the physics.

### C. Keep the copies

The editor now says that it is compiling the engine and counts the files, so the wait is explained. On the
owner's PC a changed limit costs about 1.5 minutes for the converter and 2.7 for the PC host.

## Recommendation

Option A. It removes most of the wait, changes nothing in the ROM, and its risk can be tested. Option B is
worth another look only for a limit that people change often.
