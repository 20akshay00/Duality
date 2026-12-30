# Testing, measuring and the hardware rules

Duality's tests run on the PC, and its measurements come from the DS. All gameplay maths is integer
maths, and sine and cosine come from a table built at compile time, so the PC and the DS compute
bit-identical results. A PC test is therefore an exact prediction of what the DS computes. What the
PC cannot predict is timing, and the behaviour of the hardware that emulators leave out. The rules
at the end of this page cover that behaviour.

## The tests

`tools\test.cmd` (or `bash tools/test.sh`) runs everything, in this order:

1. `tools/check_layers.py`: includes point down the layers only, and no folder holds more than 25
   code files.
2. `tools/check_notes.py`: every backticked path in an `AGENTS.md` still exists, and each
   `CLAUDE.md` only imports the `AGENTS.md` beside it.
3. `tools/check_spacing.py`: the editor's gaps and paddings come from its metrics.
4. The unit tests, `build/tests/host_tests.exe`, built incrementally by `tools/test.mk` from
   `tests/`, whose folders mirror the source folders. They cover the engine, the asset pipeline,
   the PC's hardware models, and the editor's plain-C++ parts.
5. `tools/replay_test.sh`: a replay of `examples/hilltop` in the PC host, end to end, when its PC build
   exists.
6. The docs reader's tests, `build/tests/dldoc_tests.exe`, where libclang is installed.

Tests are functions written as `TEST(name)` that register themselves, with `CHECK(cond)` and
`CHECK_PANICS(statement)`. In the PC build `DL_ASSERT` throws instead of halting, so a test can
expect a panic. Code that can run at compile time is also checked by `static_assert`s in
`duality/core/tests.cpp`, which every DS and PC build evaluates. The test build compiles with UBSan
in trap mode, so undefined behaviour such as a signed overflow stops the test at the faulty line.
The PC host's debug builds trap the same way.

Some tests check rules of the code base itself. The test build compiles every engine source except
`duality/platform/nds/`, so engine code that includes a libnds header fails to build. Another test
fails when a registered type, property, signal, method or enum value has no `///` documentation.
The hardware models' tests compare their pixels with captures from melonDS.

The continuous integration (CI) workflow, `.github/workflows/build.yml`, runs on Linux. It installs
the toolchain and runs `tools/test.sh`, then builds the editor, the DS ROMs of the examples, the PC
hosts and the release packages. A second workflow, `pages.yml`, builds this site and publishes it on
GitHub Pages.

## Measuring

Timing only means something on the DS or in melonDS. The PC is many times faster, and its host
never drops a frame.

- `platform::ticks()` and `platform::ticksToMicros()` read a hardware timer cascade on the DS.
- `FrameWatch` (`duality/frame_watch.h`) times each stage of every frame and counts dropped frames.
  Every second with a drop writes a log line, and `app::showFrameTimes(true)` shows the stages'
  averages on the debug text layer.
- A replay build (`build REPLAY=replays/FILE.txt`) plays an input script on the DS from the first
  frame, so the same play can be measured on every run. At the end it shows the worst second and
  the slowest single frame. `examples/platformer/replays/crowd_run.txt` (a busy 2D frame),
  `examples/showcase/replays/hub_tour.txt` (scene changes) and the wizard's
  `replays/burn_and_keep_casting.txt` (3D) are the ones measured in docs/perf-plan.md.
- `build PROFILE=1 REPLAY=replays/FILE.txt` makes a ROM that plays the script and also samples which
  instruction is running, 4,200 times a second. It writes `duality_profile.bin` to the card, and
  `python tools/ds_profile.py duality_profile.bin build/ds-profile/NAME.elf` lists the functions by their time a
  frame. `--function NAME` shows one function by instruction, and `--thumb` lists the costliest Thumb code. In
  melonDS, the tool also reads the card's image. The stage times say which part of a frame is slow, and the
  profile says why. Use it before changing code for speed. Other ROMs hold none of it.
- `build CHECKS=replays/LIST.list` makes one ROM that plays a list of scenes and scripts in turn
  (`duality/replay_checks.h`). After each it reports the frame times and a checksum of the game's state, on the card in
  `duality_checks.txt` and in the log. `python tools/compare_checks.py EXPECTED REPORT` compares two consoles'
  reports of the same build, usually melonDS's with a DSi's. A scene that ends in another state on the DSi shows a
  difference between the hardware and the emulator, or a script that depends on the clock or on the card. The
  checksum says nothing about the picture or the sound. `examples/showcase/replays/dsi.list` covers most of the
  showcase in four minutes. `python tools/dsi_session.py FOLDER ROM...` sends such ROMs, built with `DEBUG=1`, to a
  DSi in turn over Wi-Fi and keeps their logs.
- The DSi runs its ARM9 at 134 MHz against the DS's 67 MHz, so a frame that fits on a DSi may
  drop frames on a DS. melonDS and DeSmuME run at the DS's speed by default.

A function marked `DL_HOT` goes into the ARM9's instruction memory (ITCM, 32 KB beside the CPU,
read without waiting) and is compiled as 32-bit ARM code, faster than the Thumb code of the rest. It
is reserved for the few loops that measurements show dominate a frame, such as building the line
tables, and such code does its per-frame work once instead of once per line. Small functions it calls
are not inlined across the switch from Thumb by themselves: each stays a call out to Thumb code in main
RAM until marked `DL_HOT_HELPER` (`Node2D::propagate` gained a third from that; the disassembly,
`arm-none-eabi-objdump -d -C` on the ELF, shows which calls remain).

## The hardware rules

melonDS does not emulate the ARM9's data cache, so the bugs below pass every emulator run and show
only on a console.

- **DMA from memory the CPU wrote needs `DC_FlushRange` first.** Direct memory access (DMA) reads
  RAM directly and does not see the data cache, so it copies stale bytes. All VRAM uploads go
  through one function that flushes first. Constant data the CPU never wrote is safe.
- **The ARM7 writes main RAM behind the ARM9's cache.** Invalidate the range before reading what
  the ARM7 wrote, such as the microphone's buffer.
- **DMA cannot read DTCM**, the ARM9's fast data memory where the stack lives. A local buffer is
  copied by the CPU.
- **VRAM ignores 8-bit writes**, and `memset` may use them. Write 16 bits at a time.
- **No heap allocation during gameplay.** Nodes live in scene memory, spawned objects in pools, and
  scratch data in frame memory, and each panics with a clear message when it is full.
- **All gameplay maths in fixed point**, never `float`. The ARM9 has no floating-point unit.
- **No libnds outside `duality/platform/nds/`.** `core/math/scalar/intrinsics.h` is the one
  `#if defined(__NDS__)` switch, for the hardware divider and square root unit.

A test on a console costs far more than a run in melonDS. A hardware problem is checked in melonDS
first, and a check meant for the console prints its reason and its raw values, so one round on the
DSi answers the question.

## Decisions

**Unit tests on the PC.** The tests compile with an ordinary PC compiler and run natively in seconds,
with a debugger and UBSan, and integer maths makes the PC's results the DS's. The cost is that timing,
the cache and VRAM are tested only on the DS, which the hardware rules above guard.

**One VRAM upload function.** Every copy into VRAM goes through one function that flushes the cache.
A forgotten flush shows only on hardware, as garbage graphics, and one shipped to a DSi in
blimp-chicken-ds before it was caught. One path makes the flush impossible to forget.

**Rules enforced by checks.** The layers, the documentation of every registered
member, the absence of libnds in engine code, and the paths in the notes each fail a check when
broken. A rule that only a reviewer remembers drifts.

## Folders

- `tools/test.sh`, `tools/test.cmd`, `tools/test.mk`: the test run
- `tools/check_layers.py`, `check_notes.py`, `check_spacing.py`: the code base's own checks
- `tests/`: the unit tests, mirroring the source folders
- `duality/core/tests.cpp`: the compile-time tests
- `duality/frame_watch.*`, `duality/input_replay.h`: frame times and DS replays
- `.github/workflows/build.yml`: the CI build
