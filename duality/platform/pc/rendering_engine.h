// RenderingEngine: the PC host's model of the DS rendering engine (docs/3d.html, section 5e): it
// turns the geometry engine's PolygonList (polygon_list.h) into the 256 x 192 picture the main
// engine shows as BG0. Per pixel it keeps what the DS keeps: a colour (6 bits per channel), an
// alpha (5 bits; 0 lets the 2D layers behind show through), a depth, the polygon IDs and the fog
// flag. PC only, SDL-free (the tests compile it).
//
// Scope (docs/3d-plan.md, Decisions, "PC renderer"): correct in what a person notices, not
// bit-exact. Written from GBATEK; where it is silent or the hardware is too intricate to model
// here, our choices (listed in 3d.html 5e, "Known differences" there when melonDS disagrees):
//   - coverage: a pixel is drawn when its centre is inside the polygon, the top and left edges
//     included, the bottom and right excluded (vertices sit on pixel corners, so a polygon from
//     (0, 0) to (256, 192) covers the screen exactly); the DS's own edge rules (x-major edges,
//     the right edge's pixels) are approximated by this;
//   - lines (wireframe, alpha 0) and zero-area polygons: each edge drawn as a one-pixel line;
//   - interpolation: colours and texture coordinates perspective-correct by w, w itself too;
//     z linear on the screen (it is z / w); w reduced to 16 bits first, as the DS does, which is
//     approximate: the DS's exact precision isn't modelled;
//   - order: opaque polygons first, then translucent ones (alpha 1..30, or an A3I5 / A5I3
//     texture); both sorted by their lowest point on the screen, then their highest, unless
//     SWAP_BUFFERS asks for manual sorting of translucent ones (kept in list order);
//   - depth test "less" (or "equal" within 0x200, both buffers); the W-buffer compares w;
//   - texture blending: modulation ((a + 1) * (b + 1) - 1) / 64 per channel, decal mixes by the
//     texel's alpha; toon (mode 2) takes the toon table's entry at the vertex red as the vertex
//     colour; highlight (mode 2 with gx_control::HIGHLIGHT, from 3D-8) multiplies by the vertex red
//     and adds that entry (melonDS's reading, not GBATEK's: docs/3d.html 5g); shadow polygons
//     (mode 3) not drawn until 3D-10;
//   - translucent pixels: not drawn over a translucent pixel of the same polygon ID; blended
//     (ALPHA_BLENDING) as (new * (a + 1) + old * (31 - a)) / 32, alpha the larger of the two;
//     write depth only when POLYGON_ATTR asks; fog where both are fogged;
//   - fog (3D-9): after every polygon, fogged pixels towards FOG_COLOR by the FOG_TABLE density at
//     their depth's top 15 bits (applyFog);
//   - the per-line limit is counted (busiestLinePolygons), not emulated.
// Not yet (3D-10): edge marking, antialiasing, the rear plane bitmap, shadow volumes.

#pragma once

#include "duality/platform/display_state.h" // ThreeDState
#include "duality/platform/pc/polygon_list.h"

#include <cstdint>
#include <vector>

struct ThreeDPixel
{
    uint8_t r = 0, g = 0, b = 0;   // 6 bits per channel
    uint8_t alpha = 0;             // 5 bits: 0 transparent .. 31 opaque
    uint32_t depth = 0;            // 24 bits: z, or w with the W-buffer
    uint8_t opaqueId = 0;          // the polygon ID of the opaque polygon drawn here (or CLEAR_COLOR's)
    uint8_t translucentId = 0xFF;  // the polygon ID of the last translucent one here; 0xFF: none
    bool fog = false;
};

class RenderingEngine
{
public:
    static constexpr int WIDTH = 256, HEIGHT = 192;

    // Draws the frame's polygons over CLEAR_COLOR / CLEAR_DEPTH, with DISP3DCNT's switches
    // (ThreeDState::control), from the given texture memory (512 KB, the four slots in order)
    // and texture palette memory (96 KB).
    void render(const PolygonList &list, const ThreeDState &settings, const uint8_t *textureMemory,
                const uint16_t *texturePalettes);

    const ThreeDPixel &pixel(int x, int y) const { return picture_[size_t(y * WIDTH + x)]; }
    const ThreeDPixel *picture() const { return picture_.data(); }
    // The most polygons that touched one line in the last frame (the DS draws line by line and
    // can run out of time on a crowded line; the monitor warns, the PC draws them all).
    int busiestLinePolygons() const { return busiestLine_; }

private:
    // What is interpolated across a polygon: depth (z, 24 bits), w, colour (6 bits), texture
    // coordinates (1.11.4).
    struct Fragment
    {
        int64_t depth = 0, w = 0;
        int32_t r = 0, g = 0, b = 0, s = 0, t = 0;
    };
    // The polygon being drawn: its switches, decoded once.
    struct PolygonStyle
    {
        uint32_t attributes = 0, textureImage = 0, paletteBase = 0;
        int alpha = 31;
        bool textured = false, translucent = false;
        int id = 0;
    };

    void drawPolygon(const PolygonList &list, const GxScreenPolygon &polygon);
    void applyFog(const ThreeDState &settings); // after every polygon, over the whole picture
    void drawLine(const GxScreenVertex &a, const GxScreenVertex &b, const PolygonStyle &style);
    void plot(int x, int y, const Fragment &f, const PolygonStyle &style);
    static Fragment interpolate(const GxScreenVertex &a, const GxScreenVertex &b, int64_t position,
                                int64_t length);
    static Fragment interpolate(const Fragment &a, const Fragment &b, int64_t position, int64_t length);

    std::vector<ThreeDPixel> picture_ = std::vector<ThreeDPixel>(WIDTH * HEIGHT);
    int busiestLine_ = 0;
    // The frame's settings while drawing.
    uint16_t control_ = 0;
    int alphaTestReference_ = 0;
    uint16_t toonTable_[32] = {}; // ThreeDState::toonTable
    bool wBuffer_ = false;
    const uint8_t *textureMemory_ = nullptr;
    const uint16_t *texturePalettes_ = nullptr;
};
