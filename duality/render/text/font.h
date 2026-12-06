// Font: a bitmap font for Labels (docs/learning/text.html, section 6).
//
// Fonts are converted at build time from BDF files by dlscene
// (duality/asset_pipeline/fonts/font_converter.h), with the style (plain, drop shadow or
// 1-pixel outline) baked into the glyph images, and compiled into the game as
// globals in the generated fonts.cpp. Scene files and code find them by name:
//
//     "font": "ark12"                            // a Label's property
//     const Font *f = Font::find("ark12");
//
// A glyph image has 2 bits per pixel: 0 transparent, 3 ink, 2 edge (the
// outline or shadow). The values are also the palette entries a label's
// colours go in, and are chosen so that OR-ing glyphs together keeps ink over
// a neighbour's edge (2 | 3 = 3). Rows are padded to whole bytes; the leftmost
// pixel is in the lowest two bits, as in the hardware's 4bpp tiles. The engine's own fonts
// (fonts/*.font.json) are in every game; DEFAULT_NAME is what a Label uses
// when its scene doesn't name one.

#pragma once

#include <cstdint>

struct FontGlyph
{
    int8_t x;        // the image's left edge, relative to the pen
    int8_t y;        // the image's top edge, relative to the top of the line
    uint8_t width, height;
    uint8_t advance; // how far the pen moves after this glyph
    uint16_t offset; // where the image starts in the font's pixel data
};

class Font
{
public:
    static constexpr const char *DEFAULT_NAME = "ark12";
    static constexpr int EDGE = 2, INK = 3; // glyph pixel values (and palette entries)

    // Used by the generated fonts.cpp. Joins the list of fonts.
    Font(const char *name, int lineHeight, int firstChar, int glyphCount, const FontGlyph *glyphs,
         const uint8_t *pixels);
    Font(const Font &) = delete;
    Font &operator=(const Font &) = delete;
    ~Font(); // leaves the list

    static const Font *find(uint32_t id); // core::hashName(name); nullptr if unknown
    static const Font *find(const char *name);
    static const Font *first(); // walk with next(); the order is unspecified
    const Font *next() const { return next_; }

    const char *name() const { return name_; }
    uint32_t id() const { return id_; }
    int lineHeight() const { return lineHeight_; } // pixels, including the outline or shadow

    // The glyph for a character; '?' for characters the font doesn't have.
    const FontGlyph &glyph(int c) const;
    // Row y of a glyph's image: (width + 3) / 4 bytes.
    const uint8_t *imageRow(const FontGlyph &g, int y) const { return pixels_ + g.offset + y * ((g.width + 3) / 4); }
    // A glyph pixel: 0, INK or EDGE.
    int pixel(const FontGlyph &g, int x, int y) const { return (imageRow(g, y)[x / 4] >> (2 * (x % 4))) & 3; }

private:
    const char *name_;
    uint32_t id_;
    Font *next_;
    int lineHeight_;
    int firstChar_, glyphCount_;
    const FontGlyph *glyphs_;
    const uint8_t *pixels_;
};
