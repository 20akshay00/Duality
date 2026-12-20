// Import settings (duality/asset_pipeline/art/art_import_settings.h): reading NAME.import.json, a
// full progress bar cut into its fill levels, and a sheet cut into its frames.

#include "duality/asset_pipeline/art/art_import_settings.h"
#include "duality/core/color.h"
#include "tests/check.h"

namespace {

// A bar 8 x 2 inside a 12 x 2 image: two transparent columns on each side.
ArtImage bar()
{
    ArtImage image;
    image.width = 12;
    image.height = 2;
    std::vector<Rgba> pixels(24);
    for (int y = 0; y < 2; y++)
        for (int x = 2; x < 10; x++)
            pixels[size_t(y * 12 + x)] = {255, 0, 0, 255};
    image.frames.push_back(pixels);
    image.durationsMs.push_back(100);
    return image;
}

int opaqueInRow(const ArtImage &image, int frame, int y)
{
    int n = 0;
    for (int x = 0; x < image.width; x++)
        n += image.frames[size_t(frame)][size_t(y * image.width + x)].a >= 128;
    return n;
}

} // namespace

TEST(import_settings_are_read_and_checked)
{
    CHECK(importSettingsPath("art/ui/health.png") == "art/ui/health.import.json");
    ArtImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseImportSettings(R"({ "progressFrames": 5, "fill": "BottomToTop" })", "x", s, errors));
    CHECK(s.progressFrames == 5 && s.fill == ProgressFill::BottomToTop);
    CHECK(!parseImportSettings(R"({ "progresFrames": 5 })", "x", s, errors));
    CHECK(errors.back().find("unknown setting \"progresFrames\"") != std::string::npos);
    CHECK(!parseImportSettings(R"({ "progressFrames": 1 })", "x", s, errors));
    CHECK(!parseImportSettings(R"({ "progressFrames": 4, "fill": "Sideways" })", "x", s, errors));
    CHECK(!parseImportSettings(R"({ "fill": "LeftToRight" })", "x", s, errors)); // fill alone
}

TEST(a_full_bar_becomes_its_fill_levels)
{
    ArtImage image = bar();
    std::vector<std::string> errors;
    ArtImportSettings s;
    s.progressFrames = 5; // 0, 2, 4, 6, 8 pixels of the 8
    CHECK(applyImportSettings(s, "x", image, errors));
    CHECK(image.frames.size() == 5 && image.durationsMs.size() == 5 && image.animations.empty());
    for (int k = 0; k < 5; k++)
        CHECK(opaqueInRow(image, k, 0) == 2 * k && opaqueInRow(image, k, 1) == 2 * k);
    // Left to right: level 1 keeps the bar's first two columns (x 2 and 3).
    CHECK(image.frames[1][2].a == 255 && image.frames[1][3].a == 255 && image.frames[1][4].a == 0);

    ArtImage back = bar();
    s.fill = ProgressFill::RightToLeft;
    CHECK(applyImportSettings(s, "x", back, errors));
    CHECK(back.frames[1][9].a == 255 && back.frames[1][8].a == 255 && back.frames[1][7].a == 0);

    ArtImage tall = bar();
    s.fill = ProgressFill::BottomToTop;
    s.progressFrames = 3; // 0, 1, 2 rows of the 2
    CHECK(applyImportSettings(s, "x", tall, errors));
    CHECK(opaqueInRow(tall, 1, 1) == 8 && opaqueInRow(tall, 1, 0) == 0);
}

TEST(a_progress_bar_is_one_opaque_image)
{
    ArtImage two = bar();
    two.frames.push_back(two.frames[0]);
    std::vector<std::string> errors;
    ArtImportSettings s;
    s.progressFrames = 4;
    CHECK(!applyImportSettings(s, "x", two, errors));
    ArtImage empty = bar();
    for (Rgba &p : empty.frames[0])
        p = {};
    CHECK(!applyImportSettings(s, "x", empty, errors));
    ArtImage plain = bar();
    CHECK(applyImportSettings(ArtImportSettings{}, "x", plain, errors) && plain.frames.size() == 1); // no settings
}

// --- Sheets (frameSize) ------------------------------------------------------------------------

TEST(a_sheet_is_cut_into_its_cells_row_by_row)
{
    ArtImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseImportSettings(R"({ "frameSize": [8, 16] })", "x", s, errors));
    CHECK(s.frameSize && (*s.frameSize)[0] == 8 && (*s.frameSize)[1] == 16);
    CHECK(!parseImportSettings(R"({ "frameSize": [24, 24] })", "x", s, errors)); // not a sprite side
    CHECK(!parseImportSettings(R"({ "frameSize": [8, 8], "ninePatch": [8, 8, 8, 8] })", "x", s, errors));

    // 16 x 32, cells 8 x 16: four cells, each filled with its number as red.
    ArtImage image;
    image.width = 16;
    image.height = 32;
    std::vector<Rgba> pixels(16 * 32);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 16; x++)
            pixels[size_t(y * 16 + x)] = {uint8_t((y / 16) * 2 + x / 8), 0, 0, 255};
    image.frames.push_back(pixels);
    image.durationsMs.push_back(100);
    s = {};
    s.frameSize = std::array<int, 2>{8, 16};
    CHECK(applyImportSettings(s, "x", image, errors));
    CHECK(image.width == 8 && image.height == 16 && image.frames.size() == 4 && image.durationsMs.size() == 4);
    for (int k = 0; k < 4; k++)
        CHECK(image.frames[size_t(k)][0].r == k && image.frames[size_t(k)][8 * 16 - 1].r == k);

    ArtImage odd = bar(); // 12 x 2: not a multiple of 8 x 16
    CHECK(!applyImportSettings(s, "x", odd, errors));
    CHECK(errors.back().find("multiples") != std::string::npos);
}

// --- Palette cycles -----------------------------------------------------------------------------

TEST(import_settings_read_palette_cycles)
{
    ArtImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseImportSettings(R"({ "cycles": [ { "colors": ["#ff0000", "#00ff00", "#0000ff"], "fps": 12 } ] })", "x", s,
                              errors));
    CHECK(s.cycles.size() == 1 && s.cycles[0].fps == 12 && s.cycles[0].colors.size() == 3);
    CHECK(s.cycles[0].colors[1] == rgb15(0, 31, 0));
    CHECK(!parseImportSettings(R"({ "cycles": [ { "colors": ["#ff0000"] } ] })", "x", s, errors));      // one colour
    CHECK(!parseImportSettings(R"({ "cycles": [ { "colors": ["red", "blue"] } ] })", "x", s, errors));  // not #rrggbb
    CHECK(!parseImportSettings(R"({ "cycles": [ { "colours": ["#ff0000"] } ] })", "x", s, errors));     // a typo
    CHECK(!parseImportSettings(R"({ "cycles": [ { "colors": ["#ff0000", "#00ff00"], "fps": 0 } ] })", "x", s, errors));
}

TEST(palette_cycles_become_palette_entries)
{
    ArtImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseImportSettings(R"({ "cycles": [ { "colors": ["#0000ff", "#ff0000"], "fps": 6 } ] })", "x", s, errors));
    BakedArt art;
    art.palette = {rgb15(31, 0, 0), rgb15(0, 31, 0), rgb15(0, 0, 31)}; // sorted: entry 1 red, 3 blue
    CHECK(applyCycles(s, "x", art, errors));
    CHECK(art.cycles.size() == 1 && art.cycles[0].ticks == 10);
    CHECK(art.cycles[0].entries == (std::vector<uint8_t>{3, 1})); // in the order given
    // art.cpp carries them.
    art.name = "c";
    art.width = art.height = art.artWidth = art.artHeight = 8;
    art.frameCount = 1;
    art.tiles.assign(64, 0);
    art.frameTicks = {1};
    const std::string cpp = artToCpp({art});
    CHECK(cpp.find("static const PaletteCycle dlArtCycles0[] = {{dlArtCycle0_0, 2, 10}};") != std::string::npos);
    // A colour the image doesn't have.
    ArtImportSettings bad;
    CHECK(parseImportSettings(R"({ "cycles": [ { "colors": ["#0000ff", "#ffffff"] } ] })", "x", bad, errors));
    BakedArt other;
    other.palette = art.palette;
    errors.clear();
    CHECK(!applyCycles(bad, "x", other, errors) && errors.size() == 1);
}
