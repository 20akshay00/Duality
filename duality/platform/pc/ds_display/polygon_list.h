// PolygonList: what the DS geometry engine leaves for the rendering engine at SWAP_BUFFERS
// (docs/learning/3d.html, section 5d): the frame's vertex RAM and polygon RAM, after transforming,
// lighting, culling, clipping and the viewport. The PC host's GeometryEngine (geometry_engine.h)
// fills it; the PC renderer (3D-6) draws it. PC only, SDL-free.
//
// Sizes are the hardware's: 6144 vertices and 2048 polygons a frame. A polygon that doesn't fit
// is dropped and `overflow` set (the DS's DISP3DCNT bit 13).
//
// Units (the hardware's, as far as GBATEK says; our choices where it is silent are marked in
// geometry_engine.h):
//   x, y   whole screen pixels, y counted from the TOP (row 0); the right and bottom edge of the
//          viewport is one past its last pixel (256, 192 for the whole screen): vertices sit on
//          pixel corners, the DS has no sub-pixel vertex positions
//   depth  the Z-buffer value, 24 bits: 0 at the near plane .. 0xFFFFFF at the far plane
//   w      the clip-space w, 20.12: the W-buffer value and the perspective divisor
//   r g b  the vertex colour, 6 bits per channel (0..63; COLOR's 5 bits expanded)
//   s t    texture coordinates, 1.11.4 (16ths of a texel), after the texture matrix

#pragma once

#include "duality/platform/three_d/geometry_list.h" // GX_MAX_POLYGONS, GX_MAX_VERTICES
#include "duality/platform/three_d/gx_command.h"

#include <cstdint>

struct GxScreenVertex
{
    int32_t x = 0, y = 0;
    uint32_t depth = 0;
    int32_t w = 0;
    uint8_t r = 0, g = 0, b = 0;
    int16_t s = 0, t = 0;
    bool operator==(const GxScreenVertex &) const = default;
};

constexpr int GX_MAX_POLYGON_VERTICES = 10; // a quad clipped by all six planes
constexpr uint16_t GX_NO_SOURCE = 0xFFFF;     // a polygon from the list's own words, not a call

struct GxScreenPolygon
{
    uint16_t vertices[GX_MAX_POLYGON_VERTICES] = {}; // indices into PolygonList::vertices, in order
    uint8_t vertexCount = 0;
    bool front = true;          // the side facing the camera (anticlockwise on screen)
    uint32_t attributes = 0;    // POLYGON_ATTR as latched at BEGIN_VTXS (gxPolygonAttributes)
    uint32_t textureImage = 0;  // TEXIMAGE_PARAM when the polygon was completed
    uint32_t paletteBase = 0;   // PLTT_BASE when the polygon was completed
    uint16_t source = GX_NO_SOURCE; // tooling: the GeometryList call it came from (geometry_engine.h)
};

struct PolygonList
{
    GxScreenVertex vertices[GX_MAX_VERTICES];
    GxScreenPolygon polygons[GX_MAX_POLYGONS];
    int vertexCount = 0;   // vertex RAM in use: the DS's RAM_COUNT, bits 16-28
    int polygonCount = 0;  // polygon RAM in use: RAM_COUNT, bits 0-11
    bool overflow = false; // a polygon was dropped: polygon or vertex RAM full
    GxSwap swap;           // SWAP_BUFFERS' parameter: translucent sorting, Z- or W-buffer

    void clear()
    {
        vertexCount = polygonCount = 0;
        overflow = false;
        swap = {};
    }
};
