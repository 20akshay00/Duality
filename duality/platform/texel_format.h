// TexelFormat: the seven ways the DS's 3D hardware stores a texture's pixels (docs/learning/3d.html,
// section 5b; GBATEK "DS 3D Texture Formats"). The values are the hardware's own (TEXIMAGE_PARAM
// bits 26-28), so a format goes into the register as it is.
//
//   format         bits/texel  palette          transparency
//   A3I5           8           32 colours       8 levels per texel (3 bits)
//   Palette4       2           4 colours        colour 0 may be transparent
//   Palette16      4           16 colours       colour 0 may be transparent
//   Palette256     8           256 colours      colour 0 may be transparent
//   Compressed4x4  2 (+1)      per 4x4 block    a block may have one transparent colour
//   A5I3           8           8 colours        32 levels per texel (5 bits)
//   Direct         16          none (rgb15)     on/off (bit 15)
//
// Texels are stored row by row, the leftmost texel of a byte in its lowest bits, except
// Compressed4x4: one 32-bit word per 4x4 block (blocks row by row, each block's rows one byte
// each, 2 bits per texel), plus a 16-bit "index" per block in a second place (texture slot 1)
// saying which palette colours the block uses. That second half is 1 bit per texel.
//
// Sides are powers of two, 8 to 1024. Palettes hold rgb15 colours (2 bytes each) in texture
// palette memory: Palette4's are placed in 8-byte steps, every other format's in 16-byte steps.

#pragma once

#include <cstdint>

enum class TexelFormat : uint8_t
{
    A3I5 = 1,          // 32 colours, 8 levels of transparency per texel (glass, smoke with colour)
    Palette4 = 2,      // 4 colours, 2 bits per texel
    Palette16 = 3,     // 16 colours, 4 bits per texel
    Palette256 = 4,    // 256 colours, 8 bits per texel
    Compressed4x4 = 5, // many colours in 3 bits per texel; needs texture slot 1 for its block indices
    A5I3 = 6,          // 8 colours, 32 levels of transparency per texel (soft-edged effects)
    Direct = 7,        // 16 bits per texel, any rgb15 colour, no palette
};

constexpr int TEXTURE_SIDE_MIN = 8;
constexpr int TEXTURE_SIDE_MAX = 1024;

// Bits per texel in the main texel data (Compressed4x4: 2; its block indices add 1 more).
constexpr int texelBits(TexelFormat f)
{
    switch (f)
    {
    case TexelFormat::Palette4:      return 2;
    case TexelFormat::Palette16:     return 4;
    case TexelFormat::Compressed4x4: return 2;
    case TexelFormat::Direct:        return 16;
    default:                         return 8; // A3I5, Palette256, A5I3
    }
}

// The most colours the format's palette can hold (Direct: 0, no palette; Compressed4x4: the
// 14-bit palette index addresses 2 colours per step, so 32768).
constexpr int maxPaletteColours(TexelFormat f)
{
    switch (f)
    {
    case TexelFormat::A3I5:          return 32;
    case TexelFormat::Palette4:      return 4;
    case TexelFormat::Palette16:     return 16;
    case TexelFormat::Palette256:    return 256;
    case TexelFormat::Compressed4x4: return 32768;
    case TexelFormat::A5I3:          return 8;
    default:                         return 0; // Direct
    }
}

// Whether palette entry 0 can be made transparent (TEXIMAGE_PARAM bit 29).
constexpr bool hasTransparentColour0(TexelFormat f)
{
    return f == TexelFormat::Palette4 || f == TexelFormat::Palette16 || f == TexelFormat::Palette256;
}

// Whether each texel carries its own transparency level (translucency without sorting tricks).
constexpr bool hasTexelAlpha(TexelFormat f) { return f == TexelFormat::A3I5 || f == TexelFormat::A5I3; }

// Bytes of main texel data for one width x height image.
constexpr int texelBytes(int width, int height, TexelFormat f) { return width * height * texelBits(f) / 8; }

// Bytes of block index data (Compressed4x4 only: 2 bytes per 4x4 block; 0 for the others).
constexpr int blockIndexBytes(int width, int height, TexelFormat f)
{
    return f == TexelFormat::Compressed4x4 ? width * height / 8 : 0;
}

// The step palettes are placed at in texture palette memory, in bytes.
constexpr int paletteAlignment(TexelFormat f) { return f == TexelFormat::Palette4 ? 8 : 16; }

// The step texel data is placed at in texture memory, in bytes (TEXIMAGE_PARAM counts in 8s).
constexpr int TEXEL_ALIGNMENT = 8;

constexpr bool isTextureSide(int n) { return n >= TEXTURE_SIDE_MIN && n <= TEXTURE_SIDE_MAX && (n & (n - 1)) == 0; }

// The smallest legal side that holds `n` texels (n <= 1024); 0 if none.
constexpr int textureSideFor(int n)
{
    int side = TEXTURE_SIDE_MIN;
    while (side < n && side < TEXTURE_SIDE_MAX)
        side *= 2;
    return side >= n ? side : 0;
}

// The names files and messages use: "A3I5", "Palette4", ..., "Compressed4x4", "A5I3", "Direct".
const char *texelFormatName(TexelFormat f);
// The format of that name; false if there's none.
bool texelFormatFromName(const char *name, TexelFormat &out);
