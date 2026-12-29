# inkcpp

A C++ runtime and compiler for inkle's ink, the scripting language for dialogue and branching stories,
by Julian Benda and Brook Jensen, https://github.com/JBenda/inkcpp, **MIT licence** (`LICENSE.txt`).

- Files: from commit `a9251cf10b74d2f426c5713bfb5672cb7d25992a` (2026-11-30; reads ink JSON version
  21, writes inkcpp binary version 2): `inkcpp/` (the runtime), `inkcpp_compiler/` (JSON to binary;
  it carries its own copy of nlohmann/json), `shared/`. The CMake files, the C and Python bindings,
  the Unreal plug-in, the command-line program and the tests are not taken.
- Used by: the runtime plays stories in the ROM and the PC host (duality.mk), and in
  `tests/third_party/test_inkcpp.cpp`. The compiler is `tools/dlstory`, a PC program built once
  into `build/tools/`: duality.mk runs it on inklecate's output for each story in a game's
  `dialogue/` folder (docs/dialogue-plan.md).
- inklecate, inkle's compiler from `.ink` to JSON, is not vendored: it is a .NET program
  (https://github.com/inkle/ink/releases, v1.1.1), found at `toolchain/inklecate/`.
- Built with `inkcpp.mk` (included by duality.mk and tools/test.mk).

## Local changes

Each is marked `duality:` in the code. The first three are bugs, offered upstream from the branches
described in `FORK.md`.

- `inkcpp/runner_impl.cpp` (`runner_impl::read`) and `inkcpp/list_table.cpp` (`read_list_flag`): read
  with `memcpy` instead of through a cast pointer. Instructions are packed at any byte offset, and
  the ARM9 doesn't fault on an unaligned 32-bit read. It returns the word rotated, so the story reads
  garbage.
- `inkcpp/runner_impl.h` (`threads::set`): with a positive `limitThreadDepth` the original called
  `resize` on a fixed array and didn't compile. Now a full array stops with a message.
- `inkcpp/globals_impl.cpp`: includes `<time.h>` for `time()`, which the original reaches only
  through the C++ library's headers.
- `shared/public/system.h`: a failed check calls `ink_fail_handler` (`duality_ink_fail.cpp`, the
  engine's crash screen) instead of `fprintf` and `abort`.
- `shared/public/system.h` (`optional`): an empty one holds a zero value instead of unset memory. The
  flag was always checked first, but GCC warned in the engine's files that copy one.
- `shared/public/config.h`: the build switches (C strings, no exceptions, no run-time type
  information) are set in the header for every program but dlstory, so all files see the same
  classes. The limits are `DL_INK_*` settings with measured defaults (below).
- `inkcpp/string_block.h` and `.cpp` (new) and `inkcpp/string_table.cpp`: run-time strings (each
  line's text, choice texts, strings a story builds) live in one fixed block instead of a
  `new char[]` each. Its statistics are added to `config::statistics::string_table`.
- `inkcpp/stack.h` and `.cpp`, `inkcpp/collections/restorable.h`, `inkcpp/globals_impl.cpp`,
  `inkcpp/runner_impl.cpp` (`execute_return`): storage no longer grows while a story loops back to
  the same place (`fix/stack-growth` in `FORK.md`). A bug, offered upstream like the first three.
- `inkcpp/runner_impl.h` and `.cpp`, `include/runner.h`: `getline_alloc_steps(max_steps)` fetches a
  line in slices of at most that many instructions and returns nullptr until the line is complete.
  `advance_line`'s loop became resumable for it (`advance_line_steps`). Its state was already in
  members; only the tags' clearing waits for a line's first slice. The engine's DialogueRunner
  spreads a long line over frames with it (docs/dialogue-plan.md, D3).
- `inkcpp/snapshot_impl.h` and `.cpp`, `inkcpp/globals_impl.h` and `.cpp`, `include/globals.h`:
  `globals::snapshot_into(out, capacity)` writes the same snapshot as `create_snapshot()` into
  the caller's memory and allocates nothing, so a game saves into its own save data. The
  snapshot constructor now writes through the same `snapshot_impl::write`.
- Added `inkcpp.mk`, `duality_ink_fail.cpp` (also `ink_fail_full_limits`, the hook the engine
  fills in to name the full limits on the crash screen), `FORK.md`, this README. CMake files removed.

## Limits

All of the runtime's storage is fixed, made when a story's globals and runner are created: on the
ARM9 the globals take 8.0 KB (2 KB of it the string block) and the runner 12.0 KB with the
defaults below. Reading lines and making choices allocates nothing
(`tests/third_party/test_inkcpp.cpp` checks it). A story that outgrows a limit stops on the crash
screen. A game raises a limit in its Makefile, for example `DEFINES += -DDL_INK_RUNTIME_STACK=512`;
it then gets its own copy of the engine's compiled objects.

The defaults are about twice the most that three real stories used, each played 300 times with
random choices (2026-12-13): inkle's sample game *The Intercept* (1,700 lines of ink), a murder
mystery that uses lists (350 lines), and `familiar.ink`.

| Setting | Default | Most used | What it holds |
|---|---|---|---|
| `DL_INK_STRING_BYTES` | 2048 | 1040 | bytes of run-time strings at once (a line was up to 630 bytes) |
| `DL_INK_STRINGS` | 64 | 15 | run-time strings at once |
| `DL_INK_GLOBAL_VARIABLES` | 128 | 65 | global variables (`VAR`, and lists) |
| `DL_INK_RUNTIME_STACK` | 256 | 165 | temporary variables and the call stack |
| `DL_INK_REFERENCE_STACK` | 256 | 152 | references and the call stack |
| `DL_INK_EVAL_STACK` | 64 | 21 | values while an expression is worked out |
| `DL_INK_CONTAINER_DEPTH` | 16 | 5 | knots, stitches and choices nested |
| `DL_INK_THREAD_DEPTH` | 8 | 0 | threads (`<-`) and tunnels nested |
| `DL_INK_CHOICES` | 16 | 5 | choices offered at once |
| `DL_INK_ACTIVE_TAGS` | 16 | 2 | tags on one line |
| `DL_INK_OUTPUT_SIZE` | 128 | not measured | pieces of one line while it is built (empty between lines) |
| `DL_INK_LISTS` | 64 | 36 | list values |
| `DL_INK_LIST_TYPES` | 16 | 9 | `LIST` definitions |
| `DL_INK_LIST_FLAGS` | 128 | 33 | items across all `LIST` definitions |
| `DL_INK_EDITABLE_LISTS` | 8 | 0 | lists game code holds between lines |
| `DL_INK_VARIABLE_OBSERVERS` | 8 | 0 | game functions called when a variable changes |

These were measured before `fix/stack-growth`, which only lowers what a story uses.

A fourth story from inkcpp's tests (*Panique à Mandonez*) kept growing as it was played, by about
35 runtime-stack entries per choice. Most of it was inkcpp (`FORK.md`, `fix/stack-growth`). The
rest is the story's: its `triggers` tunnel sometimes leaves with `-> loop` instead of returning,
and ink keeps the tunnel's frame for that (inkle's runtime does too). With the fix and the story's
three exits changed to `->-> loop`, the stacks stay under 90 entries over 1,000 choices. One of its
lines needs more than 128 pieces of `DL_INK_OUTPUT_SIZE`.
