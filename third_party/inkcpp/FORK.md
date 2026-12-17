# inkcpp changes prepared for upstream

duality vendors inkcpp (README.md) and keeps its own copy of each change. The same changes,
written in inkcpp's own style and without duality's names, wait as branches in a clone of upstream
at `dsbrew/inkcpp-fork` and on a fork, one branch per change, each a single commit on upstream
`master` (`a9251cf`, 2026-11-30; still the latest on 2026-12-13).

## Where they are

Pushed on 2026-12-13 to the fork https://github.com/20akshay00/inkcpp (remote `fork` in the clone;
`origin` is upstream). No pull request has been opened; that is a separate step, one per branch.
Read inkcpp's CONTRIBUTING.md first.

## The branches

Each one was checked by compiling the changed files with GCC 16 (`-fsyntax-only`), in inkcpp's
default build and in the C-strings build without exceptions. inkcpp's own test suite was not run.

### Bugs

**`fix/unaligned-reads`**: `runner_impl::read` and `read_list_flag` read multi-byte values from the
byte-packed instruction stream through a cast pointer. That is undefined behaviour at a misaligned
address. x86 tolerates it; on ARMv5 (the DS's ARM946E-S) an unaligned 32-bit load returns the word
rotated, so the runner reads garbage and the first `inkAssert` fails. The fix copies the bytes with
`memcpy`, which compilers turn into a plain load where that is safe. Found in D0 (melonDS and a DSi).

**`fix/fixed-thread-limit`**: with a positive `limitThreadDepth`, `threads<false, N>::set` calls
`resize` on a `fixed_restorable_array`, which has none, so `runner_impl.cpp` doesn't compile. The fix
grows the array only when it is dynamic and fails with a message when a fixed one is full. Checked:
upstream `master` fails to compile with `limitThreadDepth = 10`; the branch compiles. Found in D1.

**`fix/time-include`**: `globals_impl.cpp` calls `time()` without including `<time.h>`. It compiles
where another standard header happens to include it, and fails with `INKCPP_BUILD_CLIB` against
newlib (BlocksDS). Found in D0.

**`fix/stack-growth`**: a story that loops back to the same place (a hub with choices, the usual
shape of a game) grew inkcpp's storage on every choice, until a fixed limit stopped it. With
growing limits it was a memory leak instead. Found in D1 with *Panique à Mandonez* (35
runtime-stack entries per choice); the causes were traced on 2026-12-17. Five causes, five fixes:

1. `basic_stack::define` always added an entry, so each pass through `~ temp x = 1` left one more
   `x`. It now overwrites the name in the current frame, as inkle's runtime does (one value per
   name in a call frame). A call still starts a new frame, so recursion still gets its own entry.
   `set` likewise overwrites under a save point when the entry was added after the save.
2. `collapse_to_thread` (run by `choose`) marks the other choices' scope blocks as nulled but left
   them in place, under every entry pushed later. It now removes them (`restorable::compact`).
   That is safe at that point: the only entries that count positions (thread starts and ends,
   jump markers) are all nulled by then. Skipped when a save point is open.
3. After a collapse, a thread's variables join the frame it was forked from. A recursive thread
   with parameters (Mandonez's `listExits`) left one copy of each per level per choice. Copies a
   later entry of the same name hides in the same frame are now nulled first (`null_shadowed`).
4. `->-> target` popped the tunnel and then called `start_frame<tunnel>`, which pushed a new tunnel
   frame, so each use left one frame. inkle's runtime pops the tunnel and diverts: checked with
   inklecate `-p` on a story whose target ends with `->->`, which inkle reports as an error ("Found
   tunnel onwards statement (->->), when expected end of flow") and inkcpp used to return from
   quietly. It now jumps like a divert to a variable.
5. The globals are a stack too. While the runner looks past a line's end for glue (a save point),
   `set` adds a copy of each global it changes; `forget` kept both. `forget` now nulls the entries
   that copies made under the save point hide, and the globals compact after it. Before, a story
   that changes a global after a line grew its globals by one entry per line.

Checked: with the fixes, the runtime stack
of a three-line loop stays at one entry; Mandonez's runtime stack goes from 10,730 entries after
300 random choices to about 110, and its globals stay at 67. Mandonez still grows slowly by its
own doing: its `triggers` tunnel sometimes leaves with `-> loop` instead of `->->`, which ink keeps a
frame for in inkle's runtime too; with those three exits changed to `->-> loop`, all its stacks
stay under 90 entries over 1,000 choices. The choices offered matched the unfixed runtime's,
choice for choice, over 500 random choices in three play-throughs. duality's copy is tested in
`tests/third_party/test_inkcpp.cpp` (`hub_loop.ink`, `tunnel_onwards.ink`). The branch adds the
same test to inkcpp's suite (`inkcpp_test/StackGrowth.cpp`); upstream `master` fails it (runtime
stack 31,700 entries late in the play against 3,170 early on). Unlike the other branches, inkcpp's
own suite was run, built by hand with GCC 16 (not its CMake): 81 of its 82 test cases pass on both
`master` and the branch. The 82nd, `UTF8.cpp`, fails on both for want of a JSON file the hand
build didn't copy.

### Features (more to discuss with upstream)

**`feature/fixed-string-block`**: run-time strings (each line's text, choice texts, strings a story
builds) live in one fixed block of `config::limitStringBytes` (4096) in the string table, instead of
a `new char[]` each. First-fit allocation with free neighbours merged (`string_block.h` explains
why a bump allocator won't do). It answers the `@todo use continuous memory` in
`string_table::create`. Draft: the block is always used. Upstream may want it optional, with the old
allocation when the limit is negative. duality's copy is tested in
`tests/third_party/test_inkcpp.cpp` (no allocation during play; reuse and merging in the block).

**`feature/assert-handler`**: without exceptions, a failed check prints to stderr and calls `abort`.
On a console stderr goes nowhere and the program quits without a word. With
`-DINKCPP_ASSERT_HANDLER=name`, inkcpp declares `[[noreturn]] void name(const char*)` in namespace
`ink` and calls it with the message. duality's copy calls `ink_fail_handler` directly.

**`feature/config-overrides`**: each limit in `config.h` can be set from the build
(`-DINKCPP_LIMIT_THREAD_DEPTH=16`, `-DINKCPP_MAX_CHOICES=24`, ...), so a project picks fixed sizes
without editing the header. duality's copy names them `DL_INK_*`.

Not offered: duality sets the build switches (C strings, no exceptions, no RTTI) inside
`config.h`, so every file sees the same classes. That only suits a project that always builds
inkcpp one way.

