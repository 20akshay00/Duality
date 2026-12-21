// Texture3DData: a texture's 3D form, made at build time by the art converter when the image's
// import settings say "use": "3d" or "both" (docs/learning/3d.html, section 5b). A Texture carries it beside
// (or instead of) its 2D form; the same name serves sprites and models.
//
// It is the hardware's own layout (platform/three_d/texel_format.h), ready to be copied into texture
// memory as it is: `texels` holds frameCount images one after another, each
// texelBytes(width, height, format) long; a Compressed4x4 texture also has `blockIndices`, one
// 16-bit entry per 4x4 block, frame after frame. The palette is the hardware's palette, entry 0
// first (with colour0Transparent, entry 0 is a placeholder the hardware never shows).

#pragma once

#include "duality/platform/three_d/texel_format.h"

#include <cstdint>

struct Texture3DData
{
    TexelFormat format;
    uint16_t width, height;       // powers of two, 8..1024
    uint16_t artWidth, artHeight; // the image's own size, top-left; the rest is transparent padding
    bool colour0Transparent;      // palette entry 0 is transparent (Palette4/16/256)
    uint16_t paletteColours;      // entries in `palette` (0 for Direct)
    const uint16_t *palette;      // rgb15
    const uint8_t *texels;        // frameCount images
    const uint16_t *blockIndices; // Compressed4x4 only, else nullptr

    int texelBytesPerFrame() const { return texelBytes(width, height, format); }
    int blockIndexBytesPerFrame() const { return blockIndexBytes(width, height, format); }
    int paletteBytes() const { return paletteColours * 2; }
};
