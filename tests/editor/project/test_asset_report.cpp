// Tests for the inspector's asset reports (editor/project/game_folder/asset_report.h): the DS costs
// of art and sound, and the warnings.

#include "editor/project/game_folder/asset_report.h"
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

TEST(asset_report_of_a_3d_texture)
{
    BakedArt art;
    art.has2D = false;
    art.width = art.artWidth = 48;
    art.height = art.artHeight = 64;
    art.frameCount = 1;
    BakedTexture3D t;
    t.format = TexelFormat::Compressed4x4;
    t.width = t.height = 64;
    t.artWidth = 48;
    t.artHeight = 64;
    t.frameCount = 1;
    t.palette.assign(128, 0);
    art.texture3D = t;
    const AssetReport r = artReport(art);
    CHECK(fact(r, "Kind").find("3D texture only") == 0);
    CHECK(fact(r, "3D format").find("Compressed4x4") == 0);
    CHECK(fact(r, "3D size") == "64 x 64 (the image is 48 x 64, padded with transparency)");
    CHECK(fact(r, "3D palette") == "128 palette entries, 256 B, 1.6 % of the 3D recipe's 16 KB");
    CHECK(fact(r, "3D VRAM") == "1.5 KB (1 KB texels + 512 B block indices in slot 1), 1.2 % of a 128 KB texture slot");
    CHECK(warns(r, "needs texture slot 1"));
    CHECK(warns(r, "repeating"));
    CHECK(fact(r, "Colours").empty()); // no 2D form, no 2D facts

    art.texture3D->format = TexelFormat::Palette256;
    art.texture3D->reducedFrom = 900;
    const AssetReport reduced = artReport(art);
    CHECK(fact(reduced, "3D palette").find("reduced from 900 colours") != std::string::npos);
    CHECK(warns(reduced, "were reduced"));
}

TEST(asset_report_of_a_model)
{
    ConvertedModel model;
    model.name = "props";
    model.report.polygons = 1100;
    model.report.vertices = 2100;
    model.report.commandBytes = 20480;
    model.report.textureBytes = 8192;
    model.report.paletteBytes = 64;
    model.meshes.resize(2);
    model.meshes[0].surfaces.resize(2);
    model.meshes[1].surfaces.resize(1);
    model.textureNames = {"props/Planks"};
    model.materials.resize(3);
    const AssetReport r = modelReport(model);
    CHECK(fact(r, "Polygons") == "1100 in one draw of its scene, 53.7 % of the DS's 2048 a frame");
    CHECK(fact(r, "Vertices") == "2100, 34.2 % of the 6144 a frame");
    CHECK(fact(r, "Meshes") == "2 meshes, 3 surfaces (a surface per material)");
    CHECK(fact(r, "Textures") == "1, 8 KB of texture memory (6.2 % of a 128 KB slot) and 64 B of palettes while it is shown");
    CHECK(r.warnings.size() == 1); // over half a frame's polygons
}

TEST(asset_report_of_a_models_collision_and_a_scene)
{
    ConvertedModel model;
    model.collisionMeshes.resize(1);
    model.report.collisionTrianglesNearABody = 42;
    CHECK(fact(modelReport(model), "Collision").find("at most 42 triangles near one body, of the 48") == 0);

    SceneBudget b;
    b.polygons = 1600;
    b.vertices = 3072;
    b.slotMask = 0b0011;
    b.slotBytes[0] = 128 * 1024;
    b.slotBytes[1] = 8 * 1024;
    b.paletteBytes = 2048;
    b.paletteBytesMapped = 16 * 1024;
    b.placed.resize(2);
    b.warnings = {"near the limit"};
    const AssetReport r = sceneReport(b);
    CHECK(fact(r, "Polygons").find("at most 1600 a frame, 78.1 % of the DS's 2048") == 0);
    CHECK(fact(r, "Vertices") == "at most 3072, 50.0 % of the 6144 a frame");
    CHECK(fact(r, "Textures") == "2 in 3D texture memory, slot 0: 128 KB of 128 KB; slot 1: 8 KB of 128 KB");
    CHECK(fact(r, "Palettes") == "2 KB of 16 KB");
    CHECK(r.warnings == b.warnings);
    CHECK(sceneReport(SceneBudget{}).facts.empty());
}
