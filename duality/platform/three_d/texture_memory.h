// TextureMemory: the books of the 3D engine's texture memory and texture palette memory
// (docs/learning/3d.html, section 5b): where each texture's texels and palette go in the VRAM the
// recipe gives to 3D (platform/vram_recipe.h: assignVram's textureSlots and texturePaletteBytes).
// Books only: copying into VRAM is the upload's job (3D-4).
//
// Texture memory is four 128 KB slots, one address space of 512 KB; a recipe maps some of them
// (R1: slot 0 only). Unmapped slots are never handed out. Placement:
//   - texel data at multiples of 8 bytes;
//   - Compressed4x4 is two allocations tied together: its texels in slot 0 or 2, and its block
//     indices in slot 1, at the place the hardware derives from the texels' address
//     (slot 0 + n  ->  slot 1 + n/2;   slot 2 + n  ->  slot 1 + 64 KB + n/2). So it needs
//     slot 1 and slot 0 or 2 mapped (recipes 3DBigTextures, 3DAllVram);
//   - other textures stay out of slot 1 while they fit elsewhere (slot 3 first, then 2, then 0),
//     so Compressed4x4 textures find room there.
// Palette memory: Palette4 palettes at multiples of 8 bytes, the others at multiples of 16.
//
// A fixed table of spans (core/memory/span_allocator.h), no heap: when it or the memory is full,
// allocation fails and the caller reports it.

#pragma once

#include "duality/core/memory/span_allocator.h"
#include "duality/platform/three_d/texel_format.h"

#include <cstdint>

constexpr int TEXTURE_SLOT_BYTES = 128 * 1024;
constexpr int TEXTURE_SLOT_COUNT = 4;
constexpr int TEXTURE_MEMORY_BYTES = TEXTURE_SLOT_COUNT * TEXTURE_SLOT_BYTES;
constexpr int TEXTURE_PALETTE_MEMORY_MAX = 96 * 1024; // banks E + F + G

// Where a texture's data went: byte offsets in texture memory (0..512 KB); -1: not placed.
struct TextureAllocation
{
    int32_t texelOffset = -1;
    int32_t blockIndexOffset = -1; // Compressed4x4 only
    bool valid() const { return texelOffset >= 0; }
};

class TextureMemory
{
public:
    // Everything free, over the slots in `slotMask` (bit n: slot n mapped) and `paletteBytes` of
    // palette memory. A recipe change starts the books again; textures in use re-upload (3D-4).
    void reset(uint8_t slotMask, int32_t paletteBytes);

    // Room for `frames` frames of a width x height texture in `format` (frames one after
    // another, as Texture3DData holds them). Invalid if there's none.
    TextureAllocation allocateTexels(TexelFormat format, int width, int height, int frames = 1);
    // A whole slot (the rear plane bitmap takes slots 2 and 3): invalid if it isn't mapped or any
    // of it is taken. Freed with freeTexels.
    TextureAllocation allocateSlot(int slot);
    void freeTexels(const TextureAllocation &allocation);

    // Room for a palette of `colours` entries; its byte offset in palette memory, or -1.
    int32_t allocatePalette(TexelFormat format, int colours);
    void freePalette(int32_t offset);

    // Whether this recipe can hold Compressed4x4 textures at all.
    bool canHoldCompressed4x4() const;

    // Inspection (tests, the asset report, the resource monitor).
    uint8_t slotMask() const { return slotMask_; }
    int32_t texelBytesMapped() const;
    int32_t texelBytesTaken() const { return texels_.takenBytes() - unmappedBytes_; }
    int32_t paletteBytes() const { return palettes_.capacity(); }
    int32_t paletteBytesTaken() const { return palettes_.takenBytes(); }

    static constexpr int MAX_TEXTURE_SPANS = 256;
    static constexpr int MAX_PALETTE_SPANS = 256;
    using TexelSpans = SpanAllocator<MAX_TEXTURE_SPANS + TEXTURE_SLOT_COUNT>;
    using PaletteSpans = SpanAllocator<MAX_PALETTE_SPANS>;

    // The taken spans, sorted by start (the resource monitor's maps). Each unmapped slot is one
    // span of the texel books: it is taken so that nothing is placed there.
    const TexelSpans &texelSpans() const { return texels_; }
    const PaletteSpans &paletteSpans() const { return palettes_; }

private:
    bool slotMapped(int slot) const { return (slotMask_ >> slot) & 1; }
    int32_t allocateCompressed4x4(int32_t texelBytes, int32_t indexBytes);

    TexelSpans texels_; // + one span per unmapped slot
    PaletteSpans palettes_;
    uint8_t slotMask_ = 0;
    int32_t unmappedBytes_ = 0;
};
