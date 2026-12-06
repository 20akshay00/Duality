# Ark Pixel font

Open-source pixel font by TakWolf, https://github.com/TakWolf/ark-pixel-font,
**SIL Open Font License 1.1** (`OFL.txt`). Copyright (c) 2021, TakWolf. "Ark Pixel" is a
Reserved Font Name: a modified version of the font may not use it.

- Release 2026.11.10 (GitHub release assets `ark-pixel-font-{10,12}px-proportional-bdf-v2026.11.10.zip`).
- Files (unmodified, from those archives):
  - `ark-pixel-12px-proportional-latin.bdf`
    SHA-256 af0ae7223bcb921fb937d0c35ae143de55e366f0175d038621166ce6a19ebb78
  - `ark-pixel-10px-proportional-latin.bdf`
    SHA-256 70a52748f317c6c2eb0347d347d425b38a4f6fc000788ea24142781ba08584bd
  - `OFL.txt` (identical in both archives)
- Used by: the engine's fonts (`fonts/*.font.json`). The build's font converter
  (`duality/asset_pipeline/fonts/font_converter.cpp`) reads these files and compiles the printable ASCII glyphs
  (32..126), with an outline or shadow added, into each game; the files themselves are never
  changed or shipped. The "latin" files also contain the font's other glyphs; they are kept whole
  rather than trimmed, since a trimmed file would be a modified version of the font.
