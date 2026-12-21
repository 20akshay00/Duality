// sampleTexture: one texel of a 3D texture, read straight from texture memory and texture palette
// memory as the DS's rendering engine reads it (docs/learning/3d.html, section 5e; GBATEK "DS 3D Texture
// Formats" and "DS 3D Texture Attributes"). All seven formats (platform/three_d/texel_format.h), repeat,
// flip and clamp. The DS has no filtering: the texel under the coordinate is taken (nearest).
// PC only, SDL-free (the tests compile it).

#pragma once

#include <cstdint>

// A texel's colour, 5 bits per channel, and its alpha, 5 bits (0 transparent .. 31 opaque).
struct TexelSample
{
    uint8_t r = 0, g = 0, b = 0;
    uint8_t alpha = 31;
    bool operator==(const TexelSample &) const = default;
};

// The texel at texture coordinates (s, t), in 1.11.4 (16ths of a texel), of the texture that
// TEXIMAGE_PARAM `image` and PLTT_BASE `paletteBase` describe. `textureMemory` is the four
// 128 KB texture slots in order (512 KB), `texturePalettes` the 96 KB of palette memory (in
// colours). The image's format must not be 0 (no texture).
TexelSample sampleTexture(uint32_t image, uint32_t paletteBase, int32_t s, int32_t t, const uint8_t *textureMemory,
                          const uint16_t *texturePalettes);
