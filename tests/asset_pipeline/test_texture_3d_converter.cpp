// Tests for the 3D texture converter (duality/asset_pipeline/art/texture_3d_converter.h): the format chosen,
// every format's bytes checked bit for bit against the hardware's layout, padding, frames,
// colour reduction and Compressed4x4 (through ptexconv, checked by decoding), art.cpp output,
// and the import settings that ask for it.

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/art/art_import_settings.h"
#include "duality/asset_pipeline/art/texture_3d_converter.h"
#include "tests/check.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr Rgba CLEAR{0, 0, 0, 0}, RED{255, 0, 0, 255}, GREEN{0, 255, 0, 255}, BLUE{0, 0, 255, 255},
    WHITE{255, 255, 255, 255};
constexpr uint16_t RED15 = 0x001F, GREEN15 = 0x03E0, BLUE15 = 0x7C00, WHITE15 = 0x7FFF;

ArtImage image(int w, int h, Rgba fill = CLEAR, int frames = 1)
{
    ArtImage img;
    img.width = w;
    img.height = h;
    for (int f = 0; f < frames; f++)
    {
        img.frames.push_back(std::vector<Rgba>(size_t(w * h), fill));
        img.durationsMs.push_back(100);
    }
    return img;
}

void set(ArtImage &img, int x, int y, Rgba c, int frame = 0) { img.frames[size_t(frame)][size_t(y * img.width + x)] = c; }

struct Baked
{
    bool ok;
    BakedTexture3D t;
    std::vector<std::string> errors, warnings;
};

Baked bake(const ArtImage &img, std::optional<TexelFormat> format = std::nullopt)
{
    Baked b;
    b.ok = bakeTexture3D(img, format, "test.png", b.t, b.errors, b.warnings);
    return b;
}

bool mentions(const std::vector<std::string> &lines, const char *text)
{
    for (const std::string &l : lines)
        if (l.find(text) != std::string::npos)
            return true;
    return false;
}

// Mean absolute difference per channel over the opaque source texels, 0..255.
double meanError(const ArtImage &img, const BakedTexture3D &t)
{
    const Texture3DData d = t.data();
    const std::vector<Rgba> decoded = decodeTexture3D(d);
    double sum = 0;
    int n = 0;
    for (int y = 0; y < img.height; y++)
        for (int x = 0; x < img.width; x++)
        {
            const Rgba a = img.frames[0][size_t(y * img.width + x)], b = decoded[size_t(y * t.width + x)];
            if (a.a < 128)
                continue;
            sum += std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
            n += 3;
        }
    return n ? sum / n : 0;
}

// Many distinct, smoothly varying colours (a photo-like gradient).
ArtImage gradient(int w, int h)
{
    ArtImage img = image(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            set(img, x, y, Rgba{uint8_t(x * 255 / (w - 1)), uint8_t(y * 255 / (h - 1)), uint8_t(128 + (x + y) % 64), 255});
    return img;
}

} // namespace

TEST(texture3d_two_opaque_colours_make_palette4_packed_lowest_bits_first)
{
    ArtImage img = image(8, 8, RED);
    for (int y = 0; y < 8; y++)
        for (int x = 4; x < 8; x++)
            set(img, x, y, BLUE);
    const Baked b = bake(img);
    CHECK(b.ok && b.warnings.empty());
    CHECK(b.t.format == TexelFormat::Palette4);
    CHECK(!b.t.colour0Transparent);
    CHECK(b.t.palette == (std::vector<uint16_t>{RED15, BLUE15})); // sorted, from entry 0
    CHECK(b.t.texels.size() == 16);                                 // 8 x 8 x 2 bits
    for (int row = 0; row < 8; row++)
        CHECK(b.t.texels[size_t(row * 2)] == 0x00 && b.t.texels[size_t(row * 2 + 1)] == 0x55);
}

TEST(texture3d_transparent_texels_take_entry_0)
{
    ArtImage img = image(8, 8);
    set(img, 1, 0, RED);
    set(img, 2, 0, GREEN);
    set(img, 3, 0, BLUE);
    Baked b = bake(img);
    CHECK(b.ok && b.t.format == TexelFormat::Palette4); // 3 colours + transparent
    CHECK(b.t.colour0Transparent);
    CHECK(b.t.palette == (std::vector<uint16_t>{0, RED15, GREEN15, BLUE15}));
    CHECK(b.t.texels[0] == 0xE4); // texels 0,1,2,3 -> 0b11'10'01'00
    CHECK(b.t.texels[1] == 0x00);

    set(img, 4, 0, WHITE); // a fourth colour no longer fits Palette4 with transparency
    b = bake(img);
    CHECK(b.ok && b.t.format == TexelFormat::Palette16);
    CHECK(b.t.palette.size() == 5 && b.t.palette[4] == WHITE15);
    CHECK(b.t.texels[0] == 0x10 && b.t.texels[1] == 0x32 && b.t.texels[2] == 0x04); // nibbles, low first
}

TEST(texture3d_seventeen_colours_make_palette256_one_byte_a_texel)
{
    ArtImage img = image(8, 8, Rgba{0, 0, 0, 255});
    for (int i = 0; i < 17; i++)
        set(img, i % 8, i / 8, Rgba{uint8_t(i * 8), 0, 0, 255}); // 17 reds (i = 0 is the fill)
    const Baked b = bake(img);
    CHECK(b.ok && b.t.format == TexelFormat::Palette256);
    CHECK(b.t.palette.size() == 17 && !b.t.colour0Transparent);
    for (int i = 0; i < 17; i++)
        CHECK(b.t.texels[size_t(i)] == i); // sorted by value: red i*8 is entry i
    CHECK(b.t.reducedFrom == 0);
}

TEST(texture3d_translucent_texels_choose_a5i3_or_a3i5)
{
    ArtImage img = image(8, 8);
    set(img, 0, 0, Rgba{255, 0, 0, 128}); // half transparent: level 16 of 31
    set(img, 1, 0, BLUE);
    Baked b = bake(img);
    CHECK(b.ok && b.t.format == TexelFormat::A5I3);
    CHECK(b.t.translucentTexels == 1);
    CHECK(b.t.palette == (std::vector<uint16_t>{RED15, BLUE15})); // no placeholder entry
    CHECK(b.t.texels[0] == (0 | 16 << 3));
    CHECK(b.t.texels[1] == (1 | 31 << 3));
    CHECK(b.t.texels[2] == 0); // transparent
    const std::vector<Rgba> decoded = decodeTexture3D(b.t.data());
    CHECK(decoded[0].a == 16 * 255 / 31 && decoded[0].r == 255);
    CHECK(decoded[2].a == 0);

    for (int i = 0; i < 8; i++) // 10 colours: more than A5I3's 8
        set(img, i, 1, Rgba{0, uint8_t(i * 32), 0, 255});
    b = bake(img);
    CHECK(b.ok && b.t.format == TexelFormat::A3I5);
    CHECK(b.t.palette.size() == 10);
    CHECK((b.t.texels[0] >> 5) == 4); // alpha 128 -> 3-bit level 4
    CHECK((b.t.texels[8] >> 5) == 7); // opaque
}

TEST(texture3d_direct_stores_rgb15_with_an_alpha_bit)
{
    ArtImage img = image(8, 8);
    set(img, 0, 0, RED);
    set(img, 1, 0, Rgba{0, 0, 255, 100}); // under 50 %: transparent in Direct
    const Baked b = bake(img, TexelFormat::Direct);
    CHECK(b.ok && b.t.format == TexelFormat::Direct);
    CHECK(b.t.palette.empty());
    CHECK(b.t.texels.size() == 128);
    CHECK(b.t.texels[0] == 0x1F && b.t.texels[1] == 0x80); // 0x801F, little-endian
    CHECK(b.t.texels[2] == 0 && b.t.texels[3] == 0);
    CHECK(mentions(b.warnings, "translucent texels")); // Direct has on/off alpha only
}

TEST(texture3d_odd_sizes_are_padded_top_left_with_transparency)
{
    const ArtImage img = image(10, 5, GREEN);
    const Baked b = bake(img);
    CHECK(b.ok);
    CHECK(b.t.width == 16 && b.t.height == 8 && b.t.artWidth == 10 && b.t.artHeight == 5);
    CHECK(mentions(b.warnings, "repeating"));
    CHECK(b.t.colour0Transparent); // the padding is transparent
    const std::vector<Rgba> decoded = decodeTexture3D(b.t.data());
    CHECK(decoded[0].a == 255 && decoded[0].g == 255);
    CHECK(decoded[12].a == 0);          // right of the image
    CHECK(decoded[size_t(6 * 16)].a == 0); // below it

    const Baked tooBig = bake(image(1500, 8));
    CHECK(!tooBig.ok && mentions(tooBig.errors, "1024"));
}

TEST(texture3d_frames_follow_each_other_and_share_a_palette)
{
    ArtImage img = image(8, 8, RED, 2);
    for (int i = 0; i < 64; i++)
        img.frames[1][size_t(i)] = GREEN;
    const Baked b = bake(img);
    CHECK(b.ok && b.t.frameCount == 2 && b.t.format == TexelFormat::Palette4);
    CHECK(b.t.palette == (std::vector<uint16_t>{RED15, GREEN15}));
    CHECK(b.t.texels.size() == 32);
    CHECK(b.t.texels[0] == 0x00 && b.t.texels[16] == 0x55);
    const std::vector<Rgba> second = decodeTexture3D(b.t.data(), 1);
    CHECK(second[0].g == 255 && second[0].r == 0);
}

TEST(texture3d_decoding_exact_formats_gives_the_rounded_image_back)
{
    ArtImage img = image(16, 8, Rgba{10, 20, 30, 255});
    for (int i = 0; i < 40; i++)
        set(img, i % 16, i / 16, Rgba{uint8_t(i * 6), uint8_t(255 - i * 6), 77, 255});
    for (TexelFormat f : {TexelFormat::Palette256, TexelFormat::Direct})
    {
        const Baked b = bake(img, f);
        CHECK(b.ok && b.t.reducedFrom == 0);
        const std::vector<Rgba> decoded = decodeTexture3D(b.t.data());
        bool same = true;
        for (size_t i = 0; i < decoded.size(); i++)
            same = same && toRgb15(decoded[i]) == toRgb15(img.frames[0][i]) && decoded[i].a == 255;
        CHECK(same);
    }
}

TEST(texture3d_too_many_colours_are_reduced_by_ptexconv)
{
    const ArtImage img = gradient(32, 32); // ~1000 colours after rounding to 15 bits
    const Baked b = bake(img);
    CHECK(b.ok);
    CHECK(b.t.format == TexelFormat::Palette256);
    CHECK(b.t.reducedFrom > 256 && b.t.reducedFrom == b.t.sourceColours);
    CHECK(b.t.palette.size() <= 256 && !b.t.palette.empty());
    CHECK(b.t.texels.size() == 32 * 32);
    CHECK(meanError(img, b.t) < 4.0); // smooth gradient: close after reduction

    const Baked few = bake(img, TexelFormat::Palette16); // a named format with too few colours
    CHECK(few.ok && few.t.palette.size() <= 16 && few.t.reducedFrom > 16);
    CHECK(meanError(img, few.t) < 24.0);
}

TEST(texture3d_compressed_4x4_decodes_close_to_the_image)
{
    const ArtImage img = gradient(32, 32);
    const Baked b = bake(img, TexelFormat::Compressed4x4);
    CHECK(b.ok && b.errors.empty());
    CHECK(b.t.format == TexelFormat::Compressed4x4);
    CHECK(b.t.texels.size() == 32 * 32 / 4);       // 2 bits a texel
    CHECK(b.t.blockIndices.size() == 32 * 32 / 16); // one per 4x4 block
    CHECK(b.t.vramBytes() == 256 + 128);
    CHECK(!b.t.palette.empty());
    for (uint16_t index : b.t.blockIndices) // every block's colours lie inside the palette
        CHECK(size_t(index & 0x3FFF) * 2 + 2 <= b.t.palette.size());
    CHECK(meanError(img, b.t) < 6.0);
    CHECK(b.t.reducedFrom == 0); // encoding, not a reduction to note
}

TEST(texture3d_cache_gives_what_ptexconv_gives)
{
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "duality_texture_cache_test";
    fs::remove_all(folder);
    auto entries = [&] {
        int n = 0;
        for (const fs::directory_entry &e : fs::directory_iterator(folder))
            n += e.path().extension() == ".tex3d";
        return n;
    };
    auto same = [](const BakedTexture3D &a, const BakedTexture3D &b) {
        return a.texels == b.texels && a.blockIndices == b.blockIndices && a.palette == b.palette &&
               a.colour0Transparent == b.colour0Transparent;
    };
    const ArtImage img = gradient(32, 32);
    const Baked direct = bake(img, TexelFormat::Compressed4x4);

    setTexture3DCacheFolder(folder.string());
    const Baked stored = bake(img, TexelFormat::Compressed4x4);
    CHECK(stored.ok && same(stored.t, direct.t));
    CHECK(entries() == 1);
    const Baked loaded = bake(img, TexelFormat::Compressed4x4); // from the cache
    CHECK(loaded.ok && same(loaded.t, direct.t));
    CHECK(entries() == 1);
    CHECK(bake(img, TexelFormat::Palette16).ok); // other settings: an entry of their own
    CHECK(entries() == 2);

    for (const fs::directory_entry &e : fs::directory_iterator(folder)) // a damaged entry is converted again
        fs::resize_file(e.path(), 10);
    const Baked again = bake(img, TexelFormat::Compressed4x4);
    CHECK(again.ok && same(again.t, direct.t));

    setTexture3DCacheFolder("");
    fs::remove_all(folder);
}

TEST(texture3d_compressed_4x4_keeps_transparent_texels)
{
    ArtImage img = gradient(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 8; x++)
            set(img, x, y, CLEAR);
    const Baked b = bake(img, TexelFormat::Compressed4x4);
    CHECK(b.ok);
    const std::vector<Rgba> decoded = decodeTexture3D(b.t.data());
    bool leftClear = true, rightOpaque = true;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            (x < 8 ? leftClear : rightOpaque) &= (decoded[size_t(y * 16 + x)].a == (x < 8 ? 0 : 255));
    CHECK(leftClear && rightOpaque);
}

TEST(texture3d_reduction_stacks_frames_up_to_1024_texels)
{
    ArtImage img = gradient(16, 256);
    img.frames.push_back(img.frames[0]);
    img.durationsMs.push_back(100);
    const Baked two = bake(img);
    CHECK(two.ok && two.t.frameCount == 2 && two.t.texels.size() == 2u * 16 * 256);
    for (int i = 0; i < 3; i++)
    {
        img.frames.push_back(img.frames[0]);
        img.durationsMs.push_back(100);
    }
    const Baked five = bake(img); // 5 x 256 = 1280 texels high
    CHECK(!five.ok && mentions(five.errors, "1024 texels high"));
}

TEST(texture3d_import_settings_use_and_format3d)
{
    ArtImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseImportSettings(R"({ "use": "3d", "format3d": "A5I3" })", "x", s, errors));
    CHECK(s.use == ArtUse::ThreeD && s.format3D == TexelFormat::A5I3 && !s.has2D() && s.has3D());
    CHECK(parseImportSettings(R"({ "use": "both" })", "x", s, errors) && s.has2D() && s.has3D() && !s.format3D);
    CHECK(parseImportSettings(R"({ })", "x", s, errors) && s.has2D() && !s.has3D());
    errors.clear();
    CHECK(!parseImportSettings(R"({ "format3d": "Palette16" })", "x", s, errors));
    CHECK(mentions(errors, "goes with \"use\""));
    CHECK(!parseImportSettings(R"({ "use": "3d", "format3d": "4x4" })", "x", s, errors));
    CHECK(!parseImportSettings(R"({ "use": "three" })", "x", s, errors));
    CHECK(!parseImportSettings(R"({ "use": "3d", "progressFrames": 4 })", "x", s, errors));
}

TEST(texture3d_only_images_write_a_texture_without_2d_pixels)
{
    ArtImage img = image(8, 8, RED);
    BakedArt art;
    std::vector<std::string> errors, warnings;
    CHECK(bakeArtTiming(img, "props/crate", "crate.png", art, errors));
    CHECK(!art.has2D && art.frameCount == 1 && art.frameTicks == std::vector<int>{6});
    BakedTexture3D t;
    CHECK(bakeTexture3D(img, std::nullopt, "crate.png", t, errors, warnings));
    art.texture3D = t;
    const std::string cpp = artToCpp({art});
    CHECK(cpp.find("3D only") != std::string::npos);
    CHECK(cpp.find("dlArtTiles0") == std::string::npos); // no 2D pixels
    CHECK(cpp.find("nullptr, nullptr, dlArtTicks0") != std::string::npos);
    CHECK(cpp.find("TextureKind::Only3D") != std::string::npos);
    CHECK(cpp.find("static const Texture3DData dlArt3D0 = {TexelFormat::Palette4, 8, 8, 8, 8, false, 1, "
                   "dlArt3DPalette0, dlArt3DTexels0, nullptr};") != std::string::npos);
    CHECK(cpp.find("nullptr, 0, &dlArt3D0};") != std::string::npos);
}

TEST(texture3d_depth_map_keeps_256_grey_levels)
{
    ArtImage img = image(3, 2, Rgba{128, 128, 128, 255});
    set(img, 0, 0, Rgba{0, 0, 0, 255});
    set(img, 1, 0, Rgba{255, 255, 255, 255});
    set(img, 2, 0, Rgba{7, 8, 9, 255}); // 8 levels that rgb15 would make one
    BakedTexture3D t;
    std::vector<std::string> errors;
    CHECK(bakeDepthMap(img, "d.png", t, errors));
    CHECK(t.format == TexelFormat::Palette256 && t.width == 8 && t.height == 8 && t.artWidth == 3); // 8 at least
    CHECK(t.texels[0] == 0 && t.texels[1] == 255 && t.texels[2] == 8 && t.texels[3] == 255); // padding: far
    CHECK(t.texels[8] == 128 && t.texels[10] == 128 && t.texels[11] == 255 && t.texels[63] == 255);
    CHECK(t.palette.size() == 256 && t.palette[0] == 0 && t.palette[255] == WHITE15 && t.palette[8] == 0x0421);
    CHECK(!bakeDepthMap(image(2, 2, WHITE, 2), "d.png", t, errors) && mentions(errors, "one frame"));
}

TEST(texture3d_import_settings_depth_map)
{
    ArtImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseImportSettings(R"({ "depthMap": true })", "x", s, errors) && s.depthMap && s.use == ArtUse::ThreeD);
    CHECK(parseImportSettings(R"({ "depthMap": true, "use": "3d" })", "x", s, errors) && s.depthMap);
    CHECK(!parseImportSettings(R"({ "depthMap": true, "use": "both" })", "x", s, errors));
    CHECK(!parseImportSettings(R"({ "depthMap": true, "use": "3d", "format3d": "Direct" })", "x", s, errors));
    CHECK(!parseImportSettings(R"({ "depthMap": 1 })", "x", s, errors));
}
