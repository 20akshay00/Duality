// Tests for sampleTexture (platform/pc/ds_display/texture_sampler.h): one texel of each of the seven formats,
// read from texture memory as GBATEK lays them out, and repeat / flip / clamp.

#include "duality/core/color.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/pc/ds_display/texture_sampler.h"
#include "duality/platform/three_d/texel_format.h"
#include "tests/check.h"

#include <vector>

namespace {

struct TextureMemory
{
    std::vector<uint8_t> texels = std::vector<uint8_t>(512 * 1024);
    std::vector<uint16_t> palettes = std::vector<uint16_t>(48 * 1024);
};

uint32_t image(TexelFormat format, int width = 8, int height = 8, int32_t offset = 0, bool repeat = true,
               bool flip = false, bool colour0Transparent = false)
{
    GxTextureImage i;
    i.offset = offset;
    i.width = width;
    i.height = height;
    i.format = uint8_t(format);
    i.repeatS = i.repeatT = repeat;
    i.flipS = i.flipT = flip;
    i.colour0Transparent = colour0Transparent;
    return gxTextureImage(i);
}

// Texel (u, v) in 1.11.4.
TexelSample at(const TextureMemory &m, uint32_t img, int u, int v, uint32_t paletteBase = 0)
{
    return sampleTexture(img, paletteBase, u * 16, v * 16, m.texels.data(), m.palettes.data());
}

constexpr uint16_t RED = rgb15(31, 0, 0), GREEN = rgb15(0, 31, 0), BLUE = rgb15(0, 0, 31);

} // namespace

TEST(texture_sampler_palette4_reads_two_bits_lowest_first)
{
    TextureMemory m;
    m.palettes[1] = RED;
    m.palettes[2] = GREEN;
    m.texels[0] = 0b00'00'10'01; // texel 0 = 1, texel 1 = 2
    CHECK((at(m, image(TexelFormat::Palette4), 0, 0) == TexelSample{31, 0, 0, 31}));
    CHECK((at(m, image(TexelFormat::Palette4), 1, 0) == TexelSample{0, 31, 0, 31}));
    // Colour 0: opaque, or transparent when TEXIMAGE_PARAM says so.
    CHECK(at(m, image(TexelFormat::Palette4), 2, 0).alpha == 31);
    CHECK(at(m, image(TexelFormat::Palette4, 8, 8, 0, true, false, true), 2, 0).alpha == 0);
}

TEST(texture_sampler_palette_base_counts_in_8_bytes_for_palette4_and_16_for_the_others)
{
    TextureMemory m;
    m.palettes[4 + 1] = RED;  // Palette4 base 1: 8 bytes = 4 colours in
    m.palettes[8 + 1] = BLUE; // Palette16 base 1: 16 bytes = 8 colours in
    m.texels[0] = 1;
    CHECK(at(m, image(TexelFormat::Palette4), 0, 0, 1).r == 31);
    CHECK(at(m, image(TexelFormat::Palette16), 0, 0, 1).b == 31);
}

TEST(texture_sampler_palette16_and_256_rows_follow_the_width)
{
    TextureMemory m;
    m.palettes[7] = GREEN;
    m.palettes[200] = BLUE;
    m.texels[8 * 16 / 2 + 1] = 0x70; // Palette16, 16 wide: texel (3, 8) is the high nibble of byte 65
    CHECK(at(m, image(TexelFormat::Palette16, 16, 16), 3, 8).g == 31);
    m.texels[1024 + 16 * 2 + 5] = 200; // Palette256 at offset 1024: texel (5, 2)
    CHECK(at(m, image(TexelFormat::Palette256, 16, 16, 1024), 5, 2).b == 31);
}

TEST(texture_sampler_a3i5_and_a5i3_carry_alpha)
{
    TextureMemory m;
    m.palettes[3] = RED;
    m.texels[0] = uint8_t(3 | 7 << 5);  // A3I5: colour 3, alpha 7 -> 31
    m.texels[1] = uint8_t(3 | 2 << 5);  // alpha 2 -> 2 * 4 + 1 = 9
    CHECK((at(m, image(TexelFormat::A3I5), 0, 0) == TexelSample{31, 0, 0, 31}));
    CHECK(at(m, image(TexelFormat::A3I5), 1, 0).alpha == 9);
    m.texels[2] = uint8_t(3 | 17 << 3); // A5I3: colour 3, alpha 17
    CHECK((at(m, image(TexelFormat::A5I3), 2, 0) == TexelSample{31, 0, 0, 17}));
}

TEST(texture_sampler_direct_is_rgb15_with_bit_15_opaque)
{
    TextureMemory m;
    m.texels[2] = uint8_t(BLUE | 0x8000);
    m.texels[3] = uint8_t((BLUE | 0x8000) >> 8);
    CHECK((at(m, image(TexelFormat::Direct), 1, 0) == TexelSample{0, 0, 31, 31}));
    CHECK(at(m, image(TexelFormat::Direct), 0, 0).alpha == 0);
}

TEST(texture_sampler_compressed4x4_modes)
{
    TextureMemory m;
    // An 8x8 texture in slot 0 at 0: block 1 (texels 4..7 of rows 0..3) at bytes 4..7; its index
    // in slot 1 at 128 KB + 4 / 2.
    m.palettes[10] = rgb15(0, 0, 0);
    m.palettes[11] = rgb15(16, 8, 24);
    m.palettes[12] = GREEN;
    m.palettes[13] = BLUE;
    m.texels[4] = 0b11'10'01'00; // row 0: indices 0, 1, 2, 3
    const uint32_t index = 128 * 1024 + 2;
    auto setMode = [&](int mode) {
        const uint16_t entry = uint16_t(5 | mode << 14); // palette offset 5 * 4 bytes = colour 10
        m.texels[index] = uint8_t(entry);
        m.texels[index + 1] = uint8_t(entry >> 8);
    };
    const uint32_t img = image(TexelFormat::Compressed4x4);
    setMode(0);
    CHECK((at(m, img, 5, 0) == TexelSample{16, 8, 24, 31}));
    CHECK(at(m, img, 6, 0).g == 31);
    CHECK(at(m, img, 7, 0).alpha == 0);
    setMode(1); // 2: halfway between 0 and 1
    CHECK((at(m, img, 6, 0) == TexelSample{8, 4, 12, 31}));
    CHECK(at(m, img, 7, 0).alpha == 0);
    setMode(2);
    CHECK(at(m, img, 7, 0).b == 31);
    setMode(3); // 2: (5 c0 + 3 c1) / 8, 3: (3 c0 + 5 c1) / 8
    CHECK((at(m, img, 6, 0) == TexelSample{6, 3, 9, 31}));
    CHECK((at(m, img, 7, 0) == TexelSample{10, 5, 15, 31}));
}

TEST(texture_sampler_compressed4x4_in_slot_2_indexes_from_the_middle_of_slot_1)
{
    TextureMemory m;
    const int32_t offset = 2 * 128 * 1024 + 16; // block 0 of a texture 16 bytes into slot 2
    const uint32_t index = 128 * 1024 + 64 * 1024 + 8;
    m.palettes[0] = RED;
    m.texels[index + 1] = uint8_t(2 << 6); // mode 2, offset 0
    CHECK(at(m, image(TexelFormat::Compressed4x4, 8, 8, offset), 0, 0).r == 31);
}

TEST(texture_sampler_repeat_flip_and_clamp)
{
    TextureMemory m;
    m.palettes[1] = RED;
    m.texels[0] = 0x01; // only texel (0, 0) is red
    const uint32_t repeat = image(TexelFormat::Palette256, 8, 8, 0, true);
    const uint32_t flip = image(TexelFormat::Palette256, 8, 8, 0, true, true);
    const uint32_t clamp = image(TexelFormat::Palette256, 8, 8, 0, false);
    CHECK(at(m, repeat, 8, 0).r == 31);  // the next repeat starts over
    CHECK(at(m, repeat, -8, 0).r == 31);
    CHECK(at(m, flip, 8, 0).r == 0);     // mirrored: 8 is texel 7
    CHECK(at(m, flip, 15, 0).r == 31);   // and 15 is texel 0
    CHECK(at(m, clamp, -5, -3).r == 31); // clamped to the edge
    CHECK(at(m, clamp, 20, 0).r == 0);
}
