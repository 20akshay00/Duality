// RenderingEngine: the PC host's model of the DS rendering engine (docs/learning/3d.html, section 5e): it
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
//     and adds that entry (melonDS's reading, not GBATEK's: docs/learning/3d.html 5g);
//   - translucent pixels: not drawn over a translucent pixel of the same polygon ID; blended
//     (ALPHA_BLENDING) as (new * (a + 1) + old * (31 - a)) / 32, alpha the larger of the two;
//     write depth only when POLYGON_ATTR asks; fog where both are fogged;
//   - the per-line limit is counted (busiestLinePolygons), not emulated.
// The special passes (3D-10; docs/learning/3d.html 5i), after every polygon, in melonDS's order (GBATEK
// gives none): edge marking, fog, antialiasing.
//   - rear plane: CLEAR_COLOR / CLEAR_DEPTH, or with gx_control::REAR_PLANE_BITMAP two 256 x 256
//     bitmaps in texture slots 2 (colour, bit 15 alpha) and 3 (depth, bit 15 fog), scrolled by
//     CLRIMAGE_OFFSET (ThreeDState::rearPlaneOffset) and wrapping; the polygon ID is CLEAR_COLOR's;
//   - edge flags: an opaque polygon's (or wireframe's) pixels with a side neighbour outside it.
//     Edge marking colours a flagged pixel EDGE_COLOR[id / 8] when a side neighbour (off screen:
//     the rear plane) has another opaque polygon ID and is further away; drawn as is, over
//     translucent pixels too;
//   - fog (3D-9): pixels towards FOG_COLOR by the FOG_TABLE density at their depth's top 15 bits;
//   - antialiasing, approximate: an opaque polygon's pixels are drawn where it covers any of the
//     pixel's area (not only its centre), each with the area covered (5 bits). The pixel it covers
//     moves to a second layer beneath; a pixel that fails the depth test against a partly covered
//     one is tested against that second layer instead (so two polygons sharing an edge fill it
//     between them). The last pass mixes each partly covered pixel with its second layer by the
//     coverage. Edge-marked pixels count as half covered. Lines and wireframes are not smoothed
//     (the DS's glitch there is not modelled);
//   - shadow polygons (mode 3): ID 0, the mask, draws nothing but marks the pixels where it fails
//     the depth test (melonDS's reading, which its screenshot confirms; GBATEK's words suggest the
//     opposite: docs/learning/3d.html 5i);
//     the marks are cleared when a mask follows other polygons. Other IDs draw as translucent
//     polygons only on marked pixels (clearing the mark) whose opaque polygon ID differs.

#pragma once

#include "duality/platform/display_state.h" // ThreeDState
#include "duality/platform/pc/ds_display/band_workers.h"
#include "duality/platform/pc/ds_display/polygon_list.h"

#include <cstdint>
#include <memory>
#include <vector>

struct ThreeDPixel
{
    uint8_t r = 0, g = 0, b = 0;   // 6 bits per channel
    uint8_t alpha = 0;             // 5 bits: 0 transparent .. 31 opaque
    uint32_t depth = 0;            // 24 bits: z, or w with the W-buffer
    uint8_t opaqueId = 0;          // the polygon ID of the opaque polygon drawn here (or CLEAR_COLOR's)
    uint8_t translucentId = 0xFF;  // the polygon ID of the last translucent one here; 0xFF: none
    uint8_t coverage = 31;         // antialiasing: how much of the pixel the opaque polygon covers, 0..31
    bool fog = false;
    bool edge = false;             // on an opaque polygon's edge (edge marking and antialiasing look here)
    uint16_t source = GX_NO_SOURCE; // tooling: the list call whose polygon drew here last (picking)
};

class RenderingEngine
{
public:
    static constexpr int WIDTH = 256, HEIGHT = 192; // the DS's picture, the default size

    // Tooling (the editor's 3D view, 3D-12): a larger picture, drawn the same way. The geometry
    // engine must have the same screen size (GeometryEngine::setScreenSize). The rear plane
    // bitmap is stretched over it.
    void setSize(int width, int height);
    int width() const { return width_; }
    int height() const { return height_; }
    // Tooling: draws with this many threads, taking bands of rows in turn. Each band draws every polygon in
    // the same order into its own rows (with scratch of its own), so the picture is exactly the one
    // a single thread draws. Default 1 (the PC host and the tests at the DS's size).
    void setThreads(int threads) { threads_ = threads < 1 ? 1 : threads; }
    // The threads that draw the bands, kept between frames (made on first use); the editor's 3D view runs its
    // own per-pixel pass on them too.
    BandWorkers &workers();

    // Draws the frame's polygons over the rear plane, with DISP3DCNT's switches
    // (ThreeDState::control) and the special passes, from the given texture memory (512 KB, the
    // four slots in order; the rear plane bitmap in slots 2 and 3) and texture palette memory (96 KB).
    void render(const PolygonList &list, const ThreeDState &settings, const uint8_t *textureMemory,
                const uint16_t *texturePalettes);

    const ThreeDPixel &pixel(int x, int y) const { return picture_[size_t(y * width_ + x)]; }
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
        bool textured = false, translucent = false, shadow = false, smooth = false;
        int id = 0;
        uint16_t source = GX_NO_SOURCE;
    };
    // One line of a polygon: the pixels [first, end) it draws, and the fragments at its left and
    // right crossing of the line through the pixel centres (at leftX / rightX, 16 fraction bits).
    struct Span
    {
        int first = 0, end = 0;
        int64_t leftX = 0, rightX = 0;
        Fragment left, right;
    };

    // The rows [first, end) one thread draws, and its scratch: drawPolygon's spans and (antialiasing)
    // each pixel's coverage for rows first - 1 .. end (a pixel's edge flag looks one row up and down).
    struct Band
    {
        int first = 0, end = 0;
        std::vector<Span> spans;
        std::vector<uint8_t> coverage;
        bool lastWasMask = false;
        int scratchRow(int y) const { return y - (first - 1); }
    };

    // Each runs on the band's rows only.
    void clear(const ThreeDState &settings, int first, int end);
    void drawPolygon(const PolygonList &list, const GxScreenPolygon &polygon, Band &band);
    // The passes after every polygon (every band has drawn: edge marking reads its neighbours).
    void markEdges(const ThreeDState &settings, int first, int end);
    void applyFog(const ThreeDState &settings, int first, int end);
    void smoothEdges(int first, int end);
    void drawLine(const GxScreenVertex &a, const GxScreenVertex &b, const PolygonStyle &style, const Band &band);
    // `work` for every band, on threads_ threads, returning when all are done.
    template <typename Work> void eachBand(Work work);
    void plot(int x, int y, const Fragment &f, const PolygonStyle &style, int coverage = 31, bool edge = false);
    static Fragment interpolate(const GxScreenVertex &a, const GxScreenVertex &b, int64_t position,
                                int64_t length);
    static Fragment interpolate(const Fragment &a, const Fragment &b, int64_t position, int64_t length);

    int width_ = WIDTH, height_ = HEIGHT;
    std::vector<ThreeDPixel> picture_ = std::vector<ThreeDPixel>(WIDTH * HEIGHT);
    std::vector<ThreeDPixel> beneath_ = std::vector<ThreeDPixel>(WIDTH * HEIGHT); // antialiasing's second layer
    std::vector<uint8_t> shadowMarks_ = std::vector<uint8_t>(WIDTH * HEIGHT);       // the shadow mask's stencil
    std::vector<Band> bands_;
    int threads_ = 1;
    std::unique_ptr<BandWorkers> workers_; // (a pointer: the engine stays movable)
    std::vector<int> lineCounts_ = std::vector<int>(HEIGHT);
    ThreeDPixel clearPixel_;  // the rear plane's (register) pixel; the bitmap's ID and depth vary
    int busiestLine_ = 0;
    // The frame's settings while drawing.
    uint16_t control_ = 0;
    int alphaTestReference_ = 0;
    uint16_t toonTable_[32] = {}; // ThreeDState::toonTable
    bool wBuffer_ = false;
    const uint8_t *textureMemory_ = nullptr;
    const uint16_t *texturePalettes_ = nullptr;
};
