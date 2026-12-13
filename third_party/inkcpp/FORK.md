# inkcpp changes prepared for upstream

duality vendors inkcpp (README.md) and keeps its own copy of each change. The same changes,
written in inkcpp's own style and without duality's names, wait as branches in a clone of upstream
at `dsbrew/inkcpp-fork`, one branch per change, each a single commit on upstream `master`
(`a9251cf`, 2026-11-30; still the latest on 2026-12-13). No pull request has been opened.

## Publishing them

The gh token is limited to the duality repository, so `gh repo fork` failed (HTTP 403). To publish:

1. Fork https://github.com/JBenda/inkcpp on github.com (the Fork button), or allow the token to
   create repositories.
2. In `dsbrew/inkcpp-fork`: `git remote add fork https://github.com/<account>/inkcpp.git`, then
   `git push fork <branch>` for each branch below.
3. Pull requests are a separate step, one per branch. Read inkcpp's CONTRIBUTING.md first.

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

## Open question for upstream

*Panique à Mandonez* (in inkcpp's `inkcpp_test/ink/`) grows without limit as it is played: about 35
more runtime-stack entries and 18 more reference-stack entries per choice, and its global variables
and lists grow too (one play-through, random choices, after 300 choices: runtime stack 10,515,
globals 548, lists 1,416). The other stories measured level off. Whether the story's structure or
inkcpp causes it is not known. A next step: play the same choices in inkle's own runtime
(inklecate `-p`) and compare its call stack depth. If inkcpp leaks stack entries, it is a bug for
upstream, and a long game would hit duality's fixed limits.
