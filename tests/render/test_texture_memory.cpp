// Tests for platform/three_d/texel_format.h and platform/three_d/texture_memory.h: the 3D texture memory's books
// over the slots each VRAM recipe maps.

#include "duality/platform/three_d/texel_format.h"
#include "duality/platform/three_d/texture_memory.h"
#include "duality/platform/vram_recipe.h"
#include "tests/check.h"

#include <cstring>

namespace {
constexpr int KB = 1024;

TextureMemory memoryFor(const VramRecipe &recipe)
{
    const VramAssignment a = assignVram(recipe);
    TextureMemory m;
    m.reset(a.textureSlots, a.texturePaletteBytes);
    return m;
}
} // namespace

TEST(texel_formats_sizes_follow_the_hardware)
{
    CHECK(texelBytes(64, 64, TexelFormat::Palette4) == 1 * KB);
    CHECK(texelBytes(64, 64, TexelFormat::Palette16) == 2 * KB);
    CHECK(texelBytes(64, 64, TexelFormat::Palette256) == 4 * KB);
    CHECK(texelBytes(64, 64, TexelFormat::A3I5) == 4 * KB);
    CHECK(texelBytes(64, 64, TexelFormat::A5I3) == 4 * KB);
    CHECK(texelBytes(64, 64, TexelFormat::Direct) == 8 * KB);
    CHECK(texelBytes(64, 64, TexelFormat::Compressed4x4) == 1 * KB);
    CHECK(blockIndexBytes(64, 64, TexelFormat::Compressed4x4) == KB / 2); // 256 blocks of 2 bytes
    CHECK(blockIndexBytes(64, 64, TexelFormat::Palette256) == 0);
    CHECK(int(TexelFormat::Compressed4x4) == 5 && int(TexelFormat::Direct) == 7); // TEXIMAGE_PARAM values
    CHECK(textureSideFor(1) == 8 && textureSideFor(9) == 16 && textureSideFor(1024) == 1024);
    CHECK(textureSideFor(1025) == 0);
    CHECK(isTextureSide(256) && !isTextureSide(96) && !isTextureSide(4));
    TexelFormat f;
    CHECK(texelFormatFromName("A5I3", f) && f == TexelFormat::A5I3);
    CHECK(!texelFormatFromName("4x4", f));
    CHECK(std::strcmp(texelFormatName(TexelFormat::Compressed4x4), "Compressed4x4") == 0);
}

TEST(texture_memory_follows_the_recipes_slots)
{
    const TextureMemory twoD = memoryFor(VramRecipe::twoD());
    CHECK(twoD.texelBytesMapped() == 0);
    CHECK(!twoD.canHoldCompressed4x4());

    TextureMemory r1 = memoryFor(VramRecipe::threeD()); // slot 0, bank G palettes
    CHECK(r1.slotMask() == 0b0001);
    CHECK(r1.texelBytesMapped() == 128 * KB);
    CHECK(r1.paletteBytes() == 16 * KB);
    CHECK(!r1.canHoldCompressed4x4());
    CHECK(!r1.allocateTexels(TexelFormat::Compressed4x4, 64, 64).valid());

    const TextureMemory r2 = memoryFor(VramRecipe::bigTextures3D()); // slots 0 and 1
    CHECK(r2.slotMask() == 0b0011 && r2.canHoldCompressed4x4());
    const TextureMemory r3 = memoryFor(VramRecipe::allVram3D());
    CHECK(r3.slotMask() == 0b1111 && r3.texelBytesMapped() == 512 * KB);
}

TEST(texture_memory_never_hands_out_unmapped_slots)
{
    TextureMemory r1 = memoryFor(VramRecipe::threeD());
    // 128 KB in all: two 64 KB textures fit, a third doesn't.
    const TextureAllocation a = r1.allocateTexels(TexelFormat::Palette256, 256, 256);
    const TextureAllocation b = r1.allocateTexels(TexelFormat::Palette256, 256, 256);
    CHECK(a.valid() && b.valid());
    CHECK(a.texelOffset < 128 * KB && b.texelOffset < 128 * KB && a.texelOffset != b.texelOffset);
    CHECK(!r1.allocateTexels(TexelFormat::Palette16, 8, 8).valid());
    CHECK(r1.texelBytesTaken() == 128 * KB);
    r1.freeTexels(a);
    CHECK(r1.texelBytesTaken() == 64 * KB);
    CHECK(r1.allocateTexels(TexelFormat::Palette16, 8, 8).texelOffset == a.texelOffset);
}

TEST(texture_memory_keeps_ordinary_textures_out_of_slot_1)
{
    TextureMemory r3 = memoryFor(VramRecipe::allVram3D());
    const TextureAllocation first = r3.allocateTexels(TexelFormat::Direct, 256, 256); // 128 KB
    CHECK(first.texelOffset == 3 * 128 * KB);
    const TextureAllocation second = r3.allocateTexels(TexelFormat::Direct, 256, 256);
    CHECK(second.texelOffset == 2 * 128 * KB);
    const TextureAllocation third = r3.allocateTexels(TexelFormat::Direct, 256, 256);
    CHECK(third.texelOffset == 0);
    const TextureAllocation fourth = r3.allocateTexels(TexelFormat::Direct, 256, 256);
    CHECK(fourth.texelOffset == 128 * KB); // slot 1, the last place left
    CHECK(r3.texelBytesTaken() == 512 * KB);
}

TEST(texture_memory_ties_compressed_4x4_indices_to_their_texels)
{
    TextureMemory r2 = memoryFor(VramRecipe::bigTextures3D()); // slots 0 and 1
    const TextureAllocation a = r2.allocateTexels(TexelFormat::Compressed4x4, 128, 128); // 4 KB + 2 KB
    CHECK(a.texelOffset == 0 && a.blockIndexOffset == 128 * KB);
    const TextureAllocation b = r2.allocateTexels(TexelFormat::Compressed4x4, 64, 64); // 1 KB + 512 B
    CHECK(b.texelOffset == 4 * KB && b.blockIndexOffset == 128 * KB + 2 * KB);
    CHECK(r2.texelBytesTaken() == 4 * KB + 2 * KB + KB + KB / 2);

    // An ordinary texture in slot 1 where a's indices would continue blocks the search there:
    // the next 4x4 texture's texels must move past the texels matching it.
    TextureMemory m = memoryFor(VramRecipe::bigTextures3D());
    TextureAllocation ordinary;
    for (int i = 0; i < 16; i++) // fill slot 0 (16 x 8 KB), so the next ordinary one lands in slot 1
        m.allocateTexels(TexelFormat::Palette256, 128, 64);
    ordinary = m.allocateTexels(TexelFormat::Palette256, 64, 64); // 4 KB at the start of slot 1
    CHECK(ordinary.texelOffset == 128 * KB);
    for (int i = 0; i < 16; i++)
        m.freeTexels({i * 8 * KB, -1}); // slot 0 empty again
    const TextureAllocation c = m.allocateTexels(TexelFormat::Compressed4x4, 64, 64);
    CHECK(c.texelOffset == 8 * KB);                  // texels 0..8 KB would put indices on the 4 KB texture
    CHECK(c.blockIndexOffset == 128 * KB + 4 * KB);  // right after it
}

TEST(texture_memory_uses_slot_2_for_4x4_with_its_own_index_half)
{
    TextureMemory r3 = memoryFor(VramRecipe::allVram3D());
    // Slot 0's texels fill up with 4x4 (its indices fill the first half of slot 1) ...
    const TextureAllocation big = r3.allocateTexels(TexelFormat::Compressed4x4, 512, 512); // 64 KB + 32 KB
    const TextureAllocation big2 = r3.allocateTexels(TexelFormat::Compressed4x4, 512, 512);
    CHECK(big.texelOffset == 0 && big2.texelOffset == 64 * KB);
    CHECK(big2.blockIndexOffset == 128 * KB + 32 * KB);
    // ... so the next goes to slot 2, its indices into slot 1's second half.
    const TextureAllocation next = r3.allocateTexels(TexelFormat::Compressed4x4, 64, 64);
    CHECK(next.texelOffset == 256 * KB && next.blockIndexOffset == 128 * KB + 64 * KB);
    r3.freeTexels(big);
    CHECK(r3.allocateTexels(TexelFormat::Compressed4x4, 64, 64).texelOffset == 0);
}

TEST(texture_memory_places_palettes_in_their_steps)
{
    TextureMemory r1 = memoryFor(VramRecipe::threeD());
    CHECK(r1.allocatePalette(TexelFormat::Palette4, 4) == 0);   // 8 bytes
    CHECK(r1.allocatePalette(TexelFormat::Palette4, 4) == 8);   // Palette4: 8-byte steps
    CHECK(r1.allocatePalette(TexelFormat::Palette16, 16) == 16); // the others: 16-byte steps
    CHECK(r1.allocatePalette(TexelFormat::A5I3, 5) == 48);       // 10 bytes, rounded on the next one
    CHECK(r1.allocatePalette(TexelFormat::Palette4, 3) == 64);   // the A5I3 one ends at 58: next 8-byte step
    CHECK(r1.allocatePalette(TexelFormat::Palette256, 8192) == -1); // 16 KB: more than is left
    r1.freePalette(16);
    CHECK(r1.allocatePalette(TexelFormat::Palette16, 16) == 16);
    CHECK(r1.paletteBytesTaken() == 8 + 8 + 32 + 10 + 6);
}
