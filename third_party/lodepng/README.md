# LodePNG

PNG decoder and encoder by Lode Vandevenne, https://github.com/lvandeve/lodepng, **zlib licence**
(`LICENSE`, also at the top of both files).

- Files: `lodepng.h`, `lodepng.cpp`, version 20261102, from the repository's `master` branch
  (commit 7b2893e35891c0c85bee5595caafaf3c2044b409).
- SHA-256:
  - `lodepng.h`: a49b98b45ea603a05e2a77bd6b0320e7535a9c6e18aef8ce904692a3e02b87ab
  - `lodepng.cpp`: 32cdd7a395b5476a3fe4615305a99066dc4d37aaea6988643cca8b4eccc352cc
- Used by: the art converter (`duality/asset_pipeline/art/art_converter.cpp`, compiled through
  `duality/asset_pipeline/art/art_libraries.cpp`), which reads PNG images at build time; and the tests, which
  write small PNGs to read back. PC tools only, never in the ROM.

Unmodified.
