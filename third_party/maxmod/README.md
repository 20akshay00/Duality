# Maxmod (headless build)

The DS sound library, by Mukunda Johnson, Antonio Niño Díaz and contributors,
https://github.com/blocksds/maxmod, **ISC licence** (`LICENSE`).

- Version: tag `v1.25.0-blocks` (commit 8f7e2faa7db4ef5f7824af3aa601188595a5ebc3), the version
  BlocksDS ships (its `libmm9`, `arm7_maxmod.elf` and `mmutil` are v1.25.0).
- Source archive: `https://github.com/blocksds/maxmod/archive/refs/tags/v1.25.0-blocks.tar.gz`,
  SHA-256 7454436948bebe8dea6cbaf4d70e4712c5ad3b5b187b81762301e4410997501b.
- Copied from it: `include/`, `source/core/`, `source/common/`, `source/headless/` (what its
  CMake build compiles for the headless library), and `COPYING` as `LICENSE`. Unmodified.
- Used by: the PC host only (`duality/platform/pc/audio.cpp`), compiled as C with `__HEADLESS__`
  defined: the same player as on the DS, with a software mixer, fed into an SDL3 audio stream.
  The DS build uses BlocksDS' prebuilt `libmm9` and ARM7 program instead (docs/learning/sound.html).
