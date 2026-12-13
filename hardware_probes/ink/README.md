# ink probe

Answers one question for docs/dialogue-plan.md (piece D0): what inkcpp, the C++ runtime for inkle's
ink language, costs on the DS in code size, RAM and time per line. It is a raw libnds ROM, not the engine.

The ROM plays a generated story of 2,000 lines (250 knots of 8 lines, each line with a speaker tag,
always taking the first choice). It prints the load time, the mean and worst time of `getline` and
`choose`, the heap after loading and at its peak, and the last line it read.

## Rebuilding

inkcpp is not vendored yet. To rebuild:

1. Clone https://github.com/JBenda/inkcpp at commit `a9251cf10b74d2f426c5713bfb5672cb7d25992a`.
2. Copy `inkcpp/*.cpp *.h *.hpp collections/` into `source/ink/`, `inkcpp/include/*.h` into
   `source/ink/include/`, and `shared/public/*.h shared/private/*.h` into `include/`.
3. Build inkcpp's command-line tool on the PC (UCRT64 g++, `-std=c++20`, sources `inkcpp/*.cpp`,
   `inkcpp/collections/*.cpp`, `inkcpp_compiler/*.cpp`, `inkcpp_cl/*.cpp`).
4. `python gen_big.py 250 8 big.json`, then `inkcpp_cl -o data/big.bin big.json`.
5. `make` with BlocksDS (`make BASELINE=1` builds the same program without ink, to compare sizes).

The Makefile's flags are the ones inkcpp needs under BlocksDS: `INKCPP_BUILD_CLIB` (C strings, no
iostream), `INKCPP_NO_EXCEPTIONS`, `INKCPP_NO_RTTI`, and `-include time.h` (inkcpp seeds its random
numbers with `time()` without including it).

Three edits to the copied inkcpp sources are needed:

- `runner_impl.cpp`, `runner_impl::read`: replace `T val = *( const T* ) ptr;` with a
  `__builtin_memcpy` into `val`. Instructions are packed at byte offsets. The ARM9 does not fault on
  an unaligned 32-bit read; it returns the word rotated. Without this edit the story reads garbage,
  an inkcpp check fails, and the ROM quits at once.
- `list_table.cpp`, line 41: the same change for the `list_flag` read.
- `include/system.h`, `ink_assert`: replace `fprintf(stderr, ...); abort();` with `printf` and an
  endless loop, so a failed check shows its reason on screen instead of quitting the ROM.

`familiar.ink` is a hand-written example of game dialogue in ink. It compiles with inklecate v1.1.1
(https://github.com/inkle/ink/releases) and then inkcpp's compiler, and plays in `inkcpp_cl -p`.
