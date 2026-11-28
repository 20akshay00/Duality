// Tests for the inspector's asset reports (editor/project/asset_report.h): the DS costs
// of art and sound, and the warnings.

#include "editor/project/asset_report.h"
#include "tests/check.h"

namespace {

std::string fact(const AssetReport &r, const std::string &label)
{
    for (const AssetFact &f : r.facts)
        if (f.label == label)
            return f.value;
    return "";
}

bool warns(const AssetReport &r, const std::string &text)
{
    for (const std::string &w : r.warnings)
        if (w.find(text) != std::string::npos)
            return true;
    return false;
}

} // namespace

TEST(asset_sizes_read_as_people_write_them)
{
    CHECK(byteSize(512) == "512 B" && byteSize(2048) == "2 KB" && byteSize(19149) == "18.7 KB");
    CHECK(byteSize(3u * 1024 * 1024 / 2) == "1.5 MB");
}

TEST(asset_report_of_a_sprite)
{
    BakedArt art;
    art.width = art.height = 32;
    art.artWidth = 20;
    art.artHeight = 30;
    art.format = SpriteFormat::Bpp4;
    art.palette.assign(5, 0);
    art.frameCount = 4;
    art.animations = {{"Walk", 0, 4, AnimationDirection::Forward}};
    const AssetReport r = artReport(art);
    CHECK(fact(r, "Kind") == "32 x 32 sprite (the image is 20 x 30)");
    CHECK(fact(r, "Colours") == "5, 4bpp (a 16-colour palette)");
    CHECK(fact(r, "Frames") == "4; animations: Walk (4)");
    CHECK(fact(r, "VRAM") == "2 KB (4 frames of 512 B), 1.6 % of a screen's 128 KB");
    CHECK(r.warnings.empty());

    // 8bpp, mostly padding, half-transparent pixels: three warnings.
    art.format = SpriteFormat::Bpp8;
    art.palette.assign(40, 0);
    art.artWidth = art.artHeight = 10;
    art.partialAlphaPixels = 3;
    const AssetReport w = artReport(art);
    CHECK(w.warnings.size() == 3 && warns(w, "40 colours make it 8bpp") && warns(w, "padding (90.2 %)") &&
          warns(w, "3 half-transparent"));
}

TEST(asset_report_of_a_background_and_sounds)
{
    BakedArt bg;
    bg.background = true;
    bg.width = 256;
    bg.height = 192;
    bg.tileCount = 900;
    bg.palette.assign(200, 0);
    const AssetReport r = artReport(bg);
    CHECK(fact(r, "Tiles") == "900 distinct of 768 cells; 87.9 % of a screen's 1024");
    CHECK(fact(r, "VRAM") == "56.2 KB of tiles" && warns(r, "most of a screen's background tiles"));

    Pcm source, converted;
    source.rate = 44100;
    source.samples.assign(44100 * 4, 0.0f);
    converted.rate = 22050;
    converted.samples.assign(22050 * 4, 0.0f);
    const AssetReport s = effectReport(source, converted);
    CHECK(fact(s, "Length") == "4.00 s" && fact(s, "Converted") == "22050 Hz, mono, 16-bit (from 44100 Hz)");
    CHECK(fact(s, "ROM") == "172.3 KB" && warns(s, "Long for an effect"));
    CHECK(fact(musicReport(30000), "ROM") == "29.3 KB");
}

TEST(a_streamed_recording_reports_its_rom_and_ram)
{
    const AssetReport r = streamReport(25.0, 44100, 32768, 2);
    CHECK(fact(r, "Converted") == "32768 Hz, stereo, IMA-ADPCM (from 44100 Hz)");
    CHECK(fact(r, "ROM") == "807.0 KB" && fact(r, "RAM") == "32 KB while it plays (the stream's ring)");
}
