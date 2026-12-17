# ptexconv (texture conversion core)

Nintendo DS texture converter by Garhoogin, https://github.com/Garhoogin/ptexconv,
**BSD 2-Clause licence** (`LICENSE`, also at the top of each file).

- Files: the texture conversion core only, from `src/`: `texconv.c/.h` (all seven 3D texture formats,
  among them the 4x4-compressed encoder), `texture.c/.h` (format constants, sizes, a decoder),
  `isplt.c` + `palette.h` (colour reduction), `color.c/.h`. Version 1.7.2.0, branch `main`, commit
  8d16077f348cacf489bff46c3edb4435ca39edfc (2026-11-26). The command-line program, the 2D/BG
  converters, compression and stb_image are not taken.
- SHA-256 (after the line-ending change below):
  - `src/color.c`: 93ed65b765f2298ad1823077bd6abd7f1c200e7c49eb6b2bef107a12362b5669
  - `src/color.h`: 3fe2d32ff324562bd191fb6b27524e2323085bb649624ebb2f545aa0506f1881
  - `src/isplt.c`: 100e319e3119d7c6cb62a8e72541303412d869e87a31edf5655ca2a216425b74
  - `src/palette.h`: 9b1f9753595811c836acc62bbde00cd269a0bf36f5be6fd0412aae2f3382e091
  - `src/texconv.c`: ff718f8a851e4d2099fc54567769705689b9a25b6d8cb6b795312e7e69927c9c
  - `src/texconv.h`: 213e2a6e2e3b5937f11fdec88376c53bdf85d6c42049bbdb9c58e90aed382517
  - `src/texture.c`: 52c564c4fa1061525fdbcede06b82c0a5d709b4ff1b0a87f9aefb6e1d6c041a9
  - `src/texture.h`: 5cc0a727e32d8389b79f57b51a52065892bb95d7690bdd4a72e38d42486dfaf8
- Used by: the 3D texture converter (`duality/asset_pipeline/art/texture_3d_converter.cpp`) for 4x4-compressed
  textures and for reducing colours when an image has more than its format holds (docs/3d-plan.md,
  3D-3). Our own code packs every format whose colours fit, so that output is exact. PC tools only,
  never in the ROM.
- The build keeps its results between runs (`build/texture_cache/`, keyed by the pixels and
  parameters, not by this code): **on updating ptexconv, raise `TEXTURE_CACHE_FORMAT`** in
  texture_3d_converter.cpp, or old encodings are served.
- Built as C (`ptexconv.mk`, included by duality.mk, editor.mk and tools/test.mk): it is not valid C++.
- `palette.h` includes `<x86intrin.h>` / `<intrin.h>`: x86 compilers only, as it stands.

Local changes: line endings converted from CRLF to LF (the repository is LF throughout). Code unmodified.
