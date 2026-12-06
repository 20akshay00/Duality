# font8x8

8x8 monochrome bitmap font by Daniel Hepper, https://github.com/dhepper/font8x8, **public domain**
(based on Marcel Sondaar's public-domain IBM VGA font; see the header of `font8x8_basic.h`).

- File: `font8x8_basic.h` (U+0000 to U+007F), from the repository's `master` branch.
- SHA-256: 49d8df366296b203ca3211bc0672cf2a762135bf12710735b6292756b19dffd5
- Used by: `duality/render/text/debug_text.cpp` (debug text on the DS and PC: characters 32-126 become
  background tiles, about 1 KB in the ROM) and `duality/platform/pc/ds_display/display_emulator.cpp` (the PC
  host's overlays). Each glyph is 8 bytes, one per row; bit 0 is the leftmost pixel.

Unmodified.
