// Bitmaps (the screen plan's Bitmap layers): the shared bitmap palette, canvases, the renderer
// copying only changed rows, the PC host drawing them, and the converter making one from art
// with too many tiles.

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/core/hash.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/render/textures/bitmap_palette.h"
#include "duality/render/textures/canvas_texture.h"
#include "duality/render/textures/screen_plan_change.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

ScreenPlan paintPlan()
{
    ScreenPlan p = ScreenPlan::standard();
    p.roles[2] = LayerRole::Bitmap;
    p.names[2] = core::hashName("Paint");
    return p;
}

} // namespace

TEST(the_bitmap_palette_shares_entries_and_skips_the_texts)
{
    host_platform::reset();
    CHECK(bitmap_palette::reserved(0) && bitmap_palette::reserved(2) && bitmap_palette::reserved(3 + 16 * 4));
    CHECK(bitmap_palette::reserved(241) && !bitmap_palette::reserved(1) && !bitmap_palette::reserved(4 + DL_MARKUP_COLORS));
    // Each text palette keeps its markup colours (16p+4 on).
    CHECK(DL_MARKUP_COLORS == 0 || (bitmap_palette::reserved(4) && bitmap_palette::reserved(16 * 14 + 3 + DL_MARKUP_COLORS)));
    CHECK(!bitmap_palette::reserved(15 * 16 + 2)); // palette 15 is the debug text's: only its ink (241)
    const int before = bitmap_palette::used();
    const uint8_t red = bitmap_palette::acquire(rgb15(31, 0, 0));
    CHECK(red != 0 && !bitmap_palette::reserved(red));
    CHECK(bitmap_palette::acquire(rgb15(31, 0, 0)) == red); // shared
    CHECK(host_platform::counters().bgPalette[0][red] == rgb15(31, 0, 0)); // on both screens
    CHECK(host_platform::counters().bgPalette[1][red] == rgb15(31, 0, 0));
    bitmap_palette::release(red);
    bitmap_palette::release(red);
    CHECK(bitmap_palette::used() == before);
}

TEST(a_canvas_draws_with_bitmap_palette_entries_and_marks_rows)
{
    CanvasTextureOf<32, 16> canvas("test/canvas");
    canvas.fill(2, 3, 4, 2, Color::rgb(0, 31, 0));
    CHECK(canvas.get(3, 4) == Color::rgb(0, 31, 0) && canvas.get(0, 0).alpha == 0);
    canvas.texture().commitDrawn();
    CHECK(canvas.texture().changedTop() == 3 && canvas.texture().changedBottom() == 5);
    const uint32_t v = canvas.texture().bitmapVersion();
    canvas.texture().commitDrawn(); // nothing drawn since: no new version
    CHECK(canvas.texture().bitmapVersion() == v);
    canvas.line(0, 10, 31, 10, Color::rgb(31, 0, 0), 3);
    canvas.texture().commitDrawn();
    CHECK(canvas.texture().changedTop() == 9 && canvas.texture().changedBottom() == 12);
    canvas.set(5, 5, Color(0, 0)); // alpha 0: erase
    CHECK(canvas.get(5, 5).alpha == 0);
    const int held = bitmap_palette::used();
    canvas.clear();
    CHECK(bitmap_palette::used() == held - 2 && canvas.get(3, 4).alpha == 0);
}

TEST(a_bitmap_layer_copies_only_the_rows_drawn)
{
    host_platform::reset();
    screen_plan::change(Engine::Main, paintPlan());
    static CanvasTextureOf<64, 48> canvas("test/canvas_layer");
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    Background2D bg;
    bg.setTexture(&canvas.texture());
    bg.layer = "Paint";
    bg.setScreens(Screens::Top);
    root.addChild(bg);
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;
    tree.propagate();
    renderer.build(root, layout, display);
    const ImageLayerState &layer = display[Engine::Main].images[0];
    CHECK(layer.bitmap == canvas.texture().bitmapPixels() && layer.bitmapWidth == 64 && layer.bitmapHeight == 48);
    CHECK(layer.fresh && layer.changedTop == 0 && layer.changedBottom == 48); // the first time: all of it
    const uint32_t version = layer.version;

    renderer.build(root, layout, display); // nothing drawn: nothing to copy
    CHECK(!display[Engine::Main].images[0].fresh && display[Engine::Main].images[0].version == version);

    canvas.circle(10, 20, 2, Color::rgb(31, 31, 0));
    renderer.build(root, layout, display);
    CHECK(display[Engine::Main].images[0].version != version);
    CHECK(display[Engine::Main].images[0].changedTop == 18 && display[Engine::Main].images[0].changedBottom == 23);

    // The PC host draws it with the bitmap palette's colours.
    DisplayEmulator e;
    e.setPlan(Engine::Main, paintPlan());
    const uint8_t entry = canvas.texture().bitmapPixels()[20 * 64 + 10];
    const uint16_t yellow = rgb15(31, 31, 0);
    e.setBgPalette(Engine::Main, entry / 16, entry % 16, &yellow, 1);
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    e.render(display, top.data(), bottom.data());
    CHECK(top[20 * 256 + 10] == DisplayEmulator::toArgb(yellow));
    tree.unload();
    canvas.clear();
    screen_plan::change(Engine::Main, ScreenPlan::standard());
}

TEST(a_camera_layer_shows_a_direct_colour_picture)
{
    host_platform::reset();
    ScreenPlan p;
    p.roles[0] = p.roles[1] = p.roles[2] = LayerRole::Off;
    p.roles[3] = LayerRole::Camera;
    p.names[3] = core::hashName("Live");
    screen_plan::change(Engine::Main, p);
    static uint16_t pictures[2][256 * 192];
    const uint16_t red = rgb15(31, 0, 0), blue = rgb15(0, 0, 31);
    pictures[0][20 * 256 + 10] = uint16_t(red | 0x8000);
    pictures[0][20 * 256 + 11] = red; // bit 15 clear: see-through
    pictures[1][20 * 256 + 10] = uint16_t(blue | 0x8000);

    static Texture live = Texture::directColor("test/live", 192);
    CHECK(!live.hasOamForm() && !live.isBitmap());
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    Background2D bg;
    bg.setTexture(&live);
    bg.layer = "Live";
    bg.setScreens(Screens::Top);
    root.addChild(bg);
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;
    tree.propagate();
    const ImageLayerState &layer = display[Engine::Main].images[1];
    renderer.build(root, layout, display); // no picture yet
    CHECK(!layer.directBitmap && !layer.bitmap);

    DisplayEmulator e;
    e.setPlan(Engine::Main, p);
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    live.showDirect(pictures[0]);
    renderer.build(root, layout, display);
    CHECK(layer.directBitmap == pictures[0] && layer.fresh && layer.changedBottom == 192);
    const uint32_t version = layer.version;
    e.render(display, top.data(), bottom.data());
    CHECK(top[20 * 256 + 10] == DisplayEmulator::toArgb(red));
    CHECK(top[20 * 256 + 11] == top[0] && top[0] != DisplayEmulator::toArgb(red));

    renderer.build(root, layout, display); // the same picture: nothing to copy
    CHECK(layer.version == version);
    live.showDirect(pictures[1]);
    renderer.build(root, layout, display);
    CHECK(layer.version != version && !layer.fresh && layer.directBitmap == pictures[1]);
    e.render(display, top.data(), bottom.data());
    CHECK(top[20 * 256 + 10] == DisplayEmulator::toArgb(blue));
    live.showDirect(nullptr);
    renderer.build(root, layout, display);
    CHECK(layer.fresh && !layer.directBitmap);
    tree.unload();
    screen_plan::change(Engine::Main, ScreenPlan::standard());
}

TEST(art_with_too_many_tiles_becomes_a_bitmap)
{
    // 256 x 256: 1024 cells, every one different (its number in two corner pixels, one of 32 grey
    // levels each; the rest black, so no cell is another flipped), 33 colours.
    ArtImage image;
    image.width = 256;
    image.height = 256;
    image.durationsMs = {100};
    image.frames.assign(1, std::vector<Rgba>(size_t(256 * 256), Rgba{0, 0, 0, 255}));
    for (int cell = 0; cell < 1024; cell++)
    {
        const int x = (cell % 32) * 8, y = (cell / 32) * 8;
        const uint8_t lo = uint8_t((cell % 32) * 255 / 31), hi = uint8_t((cell / 32) * 255 / 31); // exact 5-bit levels
        image.frames[0][size_t(y * 256 + x)] = Rgba{lo, lo, lo, 255};         // top-left
        image.frames[0][size_t((y + 1) * 256 + x)] = Rgba{hi, 0, 0, 255};      // under it, red
    }
    BakedArt art;
    std::vector<std::string> errors, warnings;
    CHECK(bakeArt(image, "big", "big.png", art, errors, warnings));
    CHECK(art.bitmap && art.tileCount == 0 && art.tiles.size() == size_t(256 * 256));
    CHECK(art.tiles[0] >= 1 && art.palette.size() <= 224);
    CHECK(artToCpp({art}).find("TextureKind::Bitmap") != std::string::npos);

    // The game's memory for them: as much as its bitmaps need, none without any.
    CHECK(artToCpp({art}).find("dlBitmapMemory[65536]") != std::string::npos);
    BakedArt plain = art;
    plain.bitmap = false;
    CHECK(bitmapMemoryBytes({}) == 0 && bitmapMemoryBytes({plain}) == 0);
    CHECK(artToCpp({plain}).find("BitmapMemory") == std::string::npos);
    CHECK(bitmapMemoryBytes({art, plain, art}) == 2 * 65536);
    CHECK(bitmapMemoryBytes({art, art, art}) == BitmapMemory::MOST_BYTES);
}

// A bitmap's colours: 224, less 15 for each markup colour the project keeps (project.json's
// "markupColors"), which the build and the editor hand the art converter.
TEST(bitmap_colours_follow_the_projects_markup_colours)
{
    // 1024 distinct cells: the top-left pixel one of 200 colours, the next one of 6 blues; with black, 207.
    ArtImage image;
    image.width = 256;
    image.height = 256;
    image.durationsMs = {100};
    image.frames.assign(1, std::vector<Rgba>(size_t(256 * 256), Rgba{0, 0, 0, 255}));
    for (int cell = 0; cell < 1024; cell++)
    {
        const int x = (cell % 32) * 8, y = (cell / 32) * 8, k = cell % 200;
        image.frames[0][size_t(y * 256 + x)] = Rgba{uint8_t((k % 32) * 255 / 31), uint8_t((k / 32 + 1) * 255 / 31), 0, 255};
        image.frames[0][size_t(y * 256 + x + 1)] = Rgba{0, 0, uint8_t((cell / 200 + 1) * 255 / 31), 255};
    }
    BakedArt art;
    std::vector<std::string> errors, warnings;
    setMarkupColors(0);
    CHECK(bitmapColorLimit() == 224);
    CHECK(bakeArt(image, "big", "big.png", art, errors, warnings) && art.bitmap && art.palette.size() > 179);
    setMarkupColors(3);
    CHECK(!bakeArt(image, "big", "big.png", art, errors, warnings));
    CHECK(!errors.empty() && errors.back().find("179 colours") != std::string::npos);
    setMarkupColors(DL_MARKUP_COLORS_DEFAULT);
}
