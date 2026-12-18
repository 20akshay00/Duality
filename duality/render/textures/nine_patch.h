// Nine-patch art: a panel image cut by four margins into corners, edges and a centre, drawn at any
// size as hardware sprites (NinePatchRect, nodes/gui/nine_patch_rect.h). Corners stay as they are;
// edges and the centre are repeated, not stretched.
//
// A hardware sprite has one of 12 sizes, and a long side of 64 goes only with a short side of 32.
// So the converter stores each edge and the centre as pieces of every legal length (64, 32, 16, 8),
// each made by repeating that part of the image from its start, and the renderer covers a length
// with the longest pieces first: 208 = 64 + 64 + 64 + 16. Margins are 8, 16 or 32 (a corner is
// then always a legal size), and a box's sides are multiples of 8, so the cover is exact.
//
// A seam shows where a piece starts at a place the image's pattern doesn't: never for flat edges
// or patterns that repeat every 8 pixels, and for longer ones when a length isn't a multiple of
// the pattern. This file is the one place that says which piece is which size: the art converter
// and the renderer both use it.

#pragma once

#include <cstdint>

// Pieces, by index: 4 corners, then 7 strips of 4 lengths each.
//   0..3   corners: top-left, top-right, bottom-left, bottom-right
//   4 + 4 * strip + k   strip (NinePatchStrip) of length 64 >> k (k = 0..3); a slot whose size is
//                       not a hardware size (64 long and 8 or 16 thick) holds nothing.
constexpr int NINE_PATCH_PIECES = 32;

enum class NinePatchStrip : uint8_t
{
    Top,      // the top edge, its thickness the top margin
    Bottom,
    Left,     // the left edge: vertical, its thickness the left margin
    Right,
    Centre32, // the centre, in rows 32, 16 and 8 pixels high
    Centre16,
    Centre8,
};
constexpr int NINE_PATCH_STRIPS = 7;

struct NinePatchPiece
{
    uint8_t width, height; // a hardware sprite size; 0 x 0 for an empty slot
    uint16_t block;        // its first 128-byte block, counted from the texture's first
};

// Made by the art converter (art.cpp) from an image's import settings ("ninePatch").
struct NinePatchData
{
    uint8_t left, top, right, bottom; // the margins: 8, 16 or 32 each
    uint16_t blocks;                  // all pieces together, in 128-byte blocks
    NinePatchPiece pieces[NINE_PATCH_PIECES];
};

namespace nine_patch {

constexpr bool legalMargin(int m) { return m == 8 || m == 16 || m == 32; }

constexpr int pieceIndex(NinePatchStrip strip, int k) { return 4 + 4 * int(strip) + k; }

// A strip's thickness (the margin across it, or the centre row's height).
constexpr int thickness(NinePatchStrip strip, int left, int top, int right, int bottom)
{
    switch (strip)
    {
    case NinePatchStrip::Top: return top;
    case NinePatchStrip::Bottom: return bottom;
    case NinePatchStrip::Left: return left;
    case NinePatchStrip::Right: return right;
    case NinePatchStrip::Centre32: return 32;
    case NinePatchStrip::Centre16: return 16;
    case NinePatchStrip::Centre8: return 8;
    }
    return 0;
}

constexpr bool vertical(NinePatchStrip strip) { return strip == NinePatchStrip::Left || strip == NinePatchStrip::Right; }

// The longest legal piece across `thick` pixels: 64 needs a thickness of 32.
constexpr int longestPiece(int thick) { return thick == 32 ? 64 : 32; }

// A piece slot's size for these margins: 0 x 0 if the slot holds nothing.
constexpr void pieceSize(int index, int left, int top, int right, int bottom, int &width, int &height)
{
    width = height = 0;
    if (index < 4)
    {
        width = index % 2 == 0 ? left : right;
        height = index < 2 ? top : bottom;
        return;
    }
    const NinePatchStrip strip = NinePatchStrip((index - 4) / 4);
    const int length = 64 >> ((index - 4) % 4);
    const int thick = thickness(strip, left, top, right, bottom);
    if (length > longestPiece(thick))
        return;
    width = vertical(strip) ? thick : length;
    height = vertical(strip) ? length : thick;
}

// A box's size as drawn: each side a multiple of 8 (rounded down), at least its two margins.
constexpr int drawnSide(int side, int marginA, int marginB)
{
    const int rounded = side & ~7;
    return rounded < marginA + marginB ? marginA + marginB : rounded;
}

// Calls place(pieceIndex, x, y) for each piece of a box of width x height pixels (drawnSide
// already applied), x and y its top-left from the box's top-left. Pieces don't overlap.
template <typename Place>
void forEachPiece(const NinePatchData &patch, int width, int height, Place place)
{
    const int l = patch.left, t = patch.top, r = patch.right, b = patch.bottom;
    const int innerW = width - l - r, innerH = height - t - b;
    place(0, 0, 0);
    place(1, width - r, 0);
    place(2, 0, height - b);
    place(3, width - r, height - b);
    // A run of `length` pixels along a strip, longest pieces first; at(offset, k) places one.
    auto cover = [](int length, int thick, auto at) {
        int offset = 0;
        for (int k = 0, piece = 64; k < 4; k++, piece >>= 1)
            if (piece <= longestPiece(thick))
                for (; length - offset >= piece; offset += piece)
                    at(offset, k);
    };
    cover(innerW, t, [&](int x, int k) { place(pieceIndex(NinePatchStrip::Top, k), l + x, 0); });
    cover(innerW, b, [&](int x, int k) { place(pieceIndex(NinePatchStrip::Bottom, k), l + x, height - b); });
    cover(innerH, l, [&](int y, int k) { place(pieceIndex(NinePatchStrip::Left, k), 0, t + y); });
    cover(innerH, r, [&](int y, int k) { place(pieceIndex(NinePatchStrip::Right, k), width - r, t + y); });
    int y = 0;
    for (int row = 0, rowHeight = 32; row < 3; row++, rowHeight >>= 1)
        for (; innerH - y >= rowHeight; y += rowHeight)
        {
            const NinePatchStrip strip = NinePatchStrip(int(NinePatchStrip::Centre32) + row);
            cover(innerW, rowHeight, [&](int x, int k) { place(pieceIndex(strip, k), l + x, t + y); });
        }
}

} // namespace nine_patch
