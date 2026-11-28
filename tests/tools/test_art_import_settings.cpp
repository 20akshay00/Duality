// Import settings (duality/tools/art_import_settings.h): reading NAME.import.json, and a
// full progress bar cut into its fill levels.

#include "duality/tools/art_import_settings.h"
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
