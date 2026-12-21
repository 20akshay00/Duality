#include "duality/platform/pc/ds_display/texture_sampler.h"

#include "duality/platform/three_d/texel_format.h"

namespace {

constexpr uint32_t TEXTURE_BYTES = 512 * 1024;
constexpr uint32_t PALETTE_COLOURS = 96 * 1024 / 2;
constexpr uint32_t SLOT_BYTES = 128 * 1024;

// Coordinate -> texel along one side: repeated (mirrored on every other repeat when flipped),
// or clamped to the edge.
int wrap(int texel, int size, bool repeat, bool flip)
{
    if (!repeat)
        return texel < 0 ? 0 : texel >= size ? size - 1 : texel;
    const int inside = texel & (size - 1);
    return flip && (texel & size) ? size - 1 - inside : inside;
}

uint8_t textureByte(const uint8_t *memory, uint32_t at) { return memory[at % TEXTURE_BYTES]; }

uint16_t paletteColour(const uint16_t *palettes, uint32_t index) { return palettes[index % PALETTE_COLOURS]; }

TexelSample colour(uint16_t rgb15, uint8_t alpha = 31)
{
    return TexelSample{uint8_t(rgb15 & 31), uint8_t((rgb15 >> 5) & 31), uint8_t((rgb15 >> 10) & 31), alpha};
}

// Compressed4x4's blended colours, per channel.
TexelSample mix(uint16_t c0, uint16_t c1, int weight0, int weight1, int shift)
{
    TexelSample out;
    out.r = uint8_t(((c0 & 31) * weight0 + (c1 & 31) * weight1) >> shift);
    out.g = uint8_t((((c0 >> 5) & 31) * weight0 + ((c1 >> 5) & 31) * weight1) >> shift);
    out.b = uint8_t((((c0 >> 10) & 31) * weight0 + ((c1 >> 10) & 31) * weight1) >> shift);
    return out;
}

} // namespace

TexelSample sampleTexture(uint32_t image, uint32_t paletteBase, int32_t s, int32_t t, const uint8_t *textureMemory,
                          const uint16_t *texturePalettes)
{
    const int width = 8 << ((image >> 20) & 7), height = 8 << ((image >> 23) & 7);
    const int u = wrap(s >> 4, width, image & (1u << 16), image & (1u << 18));
    const int v = wrap(t >> 4, height, image & (1u << 17), image & (1u << 19));
    const uint32_t address = (image & 0xFFFF) * 8;
    const TexelFormat format = TexelFormat((image >> 26) & 7);
    const bool colour0Transparent = image & (1u << 29);
    // PLTT_BASE counts in 16 bytes (8 colours), Palette4's in 8 bytes (4 colours).
    const uint32_t palette = (paletteBase & 0x1FFF) * (format == TexelFormat::Palette4 ? 4 : 8);
    const uint32_t texel = uint32_t(v) * uint32_t(width) + uint32_t(u);

    switch (format)
    {
    case TexelFormat::A3I5:
    {
        const uint8_t byte = textureByte(textureMemory, address + texel);
        const int a = byte >> 5; // 3 bits -> 5: a * 4 + a / 2
        return colour(paletteColour(texturePalettes, palette + (byte & 31)), uint8_t(a * 4 + a / 2));
    }
    case TexelFormat::A5I3:
    {
        const uint8_t byte = textureByte(textureMemory, address + texel);
        return colour(paletteColour(texturePalettes, palette + (byte & 7)), uint8_t(byte >> 3));
    }
    case TexelFormat::Palette4:
    case TexelFormat::Palette16:
    case TexelFormat::Palette256:
    {
        const int bits = texelBits(format), perByte = 8 / bits;
        const uint8_t byte = textureByte(textureMemory, address + texel / uint32_t(perByte));
        const int index = (byte >> ((texel % uint32_t(perByte)) * uint32_t(bits))) & ((1 << bits) - 1);
        if (index == 0 && colour0Transparent)
            return TexelSample{0, 0, 0, 0};
        return colour(paletteColour(texturePalettes, palette + uint32_t(index)));
    }
    case TexelFormat::Compressed4x4:
    {
        // One 32-bit word per 4x4 block (a byte per row, 2 bits per texel); each block's 16-bit
        // index sits in slot 1: blocks in slot 0 index from its start, blocks in slot 2 from its
        // middle (64 KB in), at half the block's offset in its slot.
        const uint32_t block = uint32_t(v / 4) * uint32_t(width / 4) + uint32_t(u / 4);
        const uint32_t blockAddress = address + block * 4;
        const uint8_t row = textureByte(textureMemory, blockAddress + uint32_t(v & 3));
        const int index = (row >> ((u & 3) * 2)) & 3;
        const uint32_t indexAddress =
            SLOT_BYTES + (blockAddress / SLOT_BYTES == 2 ? SLOT_BYTES / 2 : 0) + (blockAddress % SLOT_BYTES) / 2;
        const uint16_t entry = uint16_t(textureByte(textureMemory, indexAddress) |
                                        textureByte(textureMemory, indexAddress + 1) << 8);
        const uint32_t colours = (paletteBase & 0x1FFF) * 8 + (entry & 0x3FFF) * 2; // 4 bytes a step
        const int mode = entry >> 14;
        const uint16_t c0 = paletteColour(texturePalettes, colours), c1 = paletteColour(texturePalettes, colours + 1);
        switch (index)
        {
        case 0: return colour(c0);
        case 1: return colour(c1);
        case 2:
            if (mode == 1)
                return mix(c0, c1, 1, 1, 1);
            if (mode == 3)
                return mix(c0, c1, 5, 3, 3);
            return colour(paletteColour(texturePalettes, colours + 2));
        default:
            if (mode == 2)
                return colour(paletteColour(texturePalettes, colours + 3));
            if (mode == 3)
                return mix(c0, c1, 3, 5, 3);
            return TexelSample{0, 0, 0, 0}; // modes 0 and 1: transparent
        }
    }
    case TexelFormat::Direct:
    {
        const uint32_t at = address + texel * 2;
        const uint16_t c = uint16_t(textureByte(textureMemory, at) | textureByte(textureMemory, at + 1) << 8);
        return colour(c, c & 0x8000 ? 31 : 0);
    }
    }
    return TexelSample{}; // format 0: the caller doesn't sample
}
