# cute_aseprite

Single-header reader for Aseprite files (`.aseprite` / `.ase`) by Randy Gaul,
https://github.com/RandyGaul/cute_headers, **zlib licence or public domain**, at the user's choice
(`LICENSE`, also at the end of the file).

- File: `cute_aseprite.h`, v1.04, from the repository's `master` branch
  (commit 476d688d8cdcaf1c3890a106a6421849a29ed988).
- SHA-256: 7a089cd519ec07ad0a19b17a431e4d42eebf33ba29805c2a0d674e36fa4383fe
- Used by: the art converter (`duality/asset_pipeline/art/art_converter.cpp`; the implementation is compiled in
  `duality/asset_pipeline/art/art_libraries.cpp`), which reads the layers, cels, frames, durations and tags of
  Aseprite files at build time. PC tools only, never in the ROM.
- Known limits (handled by the converter):
  - Its own flattened frames skip hidden layers but include *reference* layers, so the converter
    flattens the cels itself.
  - Aseprite 1.3 tilesets make it fail an internal assertion. The converter turns its assertions
    into a reported error.

Unmodified.
