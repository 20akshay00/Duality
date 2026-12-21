#include "duality/platform/three_d/texture_memory.h"

namespace
{
constexpr int32_t SLOT = TEXTURE_SLOT_BYTES;

int32_t alignUp(int32_t value, int32_t alignment) { return (value + alignment - 1) & ~(alignment - 1); }
} // namespace

void TextureMemory::reset(uint8_t slotMask, int32_t paletteBytes)
{
    slotMask_ = uint8_t(slotMask & 0x0F);
    texels_.reset(TEXTURE_MEMORY_BYTES);
    palettes_.reset(paletteBytes > TEXTURE_PALETTE_MEMORY_MAX ? TEXTURE_PALETTE_MEMORY_MAX : paletteBytes);
    unmappedBytes_ = 0;
    for (int slot = 0; slot < TEXTURE_SLOT_COUNT; slot++)
        if (!slotMapped(slot))
        {
            texels_.allocateAt(slot * SLOT, SLOT); // never handed out
            unmappedBytes_ += SLOT;
        }
}

int32_t TextureMemory::texelBytesMapped() const { return TEXTURE_MEMORY_BYTES - unmappedBytes_; }

bool TextureMemory::canHoldCompressed4x4() const { return slotMapped(1) && (slotMapped(0) || slotMapped(2)); }

TextureAllocation TextureMemory::allocateTexels(TexelFormat format, int width, int height, int frames)
{
    TextureAllocation out;
    const int32_t bytes = texelBytes(width, height, format) * frames;
    if (bytes <= 0)
        return out;
    if (format == TexelFormat::Compressed4x4)
    {
        const int32_t at = allocateCompressed4x4(bytes, blockIndexBytes(width, height, format) * frames);
        if (at >= 0)
        {
            out.texelOffset = at;
            out.blockIndexOffset = at < 2 * SLOT ? SLOT + at / 2 : SLOT + SLOT / 2 + (at - 2 * SLOT) / 2;
        }
        return out;
    }
    // Out of slot 1 while possible: slot 3, slots 2-3, slot 0; then anywhere.
    const int32_t windows[][2] = {{3 * SLOT, 4 * SLOT}, {2 * SLOT, 4 * SLOT}, {0, SLOT}, {0, 4 * SLOT}};
    for (const auto &w : windows)
        if ((out.texelOffset = texels_.allocate(bytes, TEXEL_ALIGNMENT, w[0], w[1])) >= 0)
            break;
    return out;
}

// Texels in slot 0 or 2 where the matching block indices in slot 1 are free too: the search
// jumps past whichever of the two ranges is taken, until both are free or the slot ends.
int32_t TextureMemory::allocateCompressed4x4(int32_t texelBytes, int32_t indexBytes)
{
    if (!slotMapped(1) || texels_.spanCount() + 2 > MAX_TEXTURE_SPANS + TEXTURE_SLOT_COUNT)
        return -1;
    const int texelSlots[] = {0, 2};
    for (int slot : texelSlots)
    {
        if (!slotMapped(slot))
            continue;
        const int32_t slotStart = slot * SLOT;
        const int32_t indexBase = slot == 0 ? SLOT : SLOT + SLOT / 2;
        int32_t at = slotStart;
        while (at + texelBytes <= slotStart + SLOT)
        {
            const int32_t texelsFreeFrom = texels_.overlapEnd(at, texelBytes);
            if (texelsFreeFrom != at)
            {
                at = alignUp(texelsFreeFrom, TEXEL_ALIGNMENT);
                continue;
            }
            const int32_t index = indexBase + (at - slotStart) / 2;
            const int32_t indicesFreeFrom = texels_.overlapEnd(index, indexBytes);
            if (indicesFreeFrom != index)
            {
                at = slotStart + alignUp((indicesFreeFrom - indexBase) * 2, TEXEL_ALIGNMENT);
                continue;
            }
            texels_.allocateAt(at, texelBytes);
            texels_.allocateAt(index, indexBytes);
            return at;
        }
    }
    return -1;
}

TextureAllocation TextureMemory::allocateSlot(int slot)
{
    TextureAllocation out;
    if (slot >= 0 && slot < TEXTURE_SLOT_COUNT && slotMapped(slot) && texels_.allocateAt(slot * SLOT, SLOT))
        out.texelOffset = slot * SLOT;
    return out;
}

void TextureMemory::freeTexels(const TextureAllocation &allocation)
{
    // (A start in an unmapped slot would be that slot's own span: never freed.)
    if (allocation.texelOffset >= 0 && slotMapped(allocation.texelOffset / SLOT))
        texels_.free(allocation.texelOffset);
    if (allocation.blockIndexOffset >= 0 && slotMapped(allocation.blockIndexOffset / SLOT))
        texels_.free(allocation.blockIndexOffset);
}

int32_t TextureMemory::allocatePalette(TexelFormat format, int colours)
{
    return colours > 0 ? palettes_.allocate(colours * 2, paletteAlignment(format)) : -1;
}

void TextureMemory::freePalette(int32_t offset) { palettes_.free(offset); }
