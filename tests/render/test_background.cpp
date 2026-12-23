// Tests for background images (step 6c, docs/learning/art.html section 8): the converter's
// background baking (distinct tiles, flips, the map), Background2D and its
// texture's VRAM, the renderer's window of cells, and the PC host's image layers.

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/render/textures/sprite_palettes.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

constexpr Rgba CLEAR{0, 0, 0, 0}, RED{255, 0, 0, 255}, GREEN{0, 255, 0, 255};

ArtImage image(int w, int h, Rgba fill = CLEAR)
{
    ArtImage img;
    img.width = w;
    img.height = h;
    img.frames.push_back(std::vector<Rgba>(size_t(w * h), fill));
    img.durationsMs.push_back(100);
    return img;
}

void set(ArtImage &img, int x, int y, Rgba c) { img.frames[0][size_t(y * img.width + x)] = c; }

constexpr uint16_t FX = 1 << 10, FY = 1 << 11; // map entry flip bits

// A 24x16 background texture: 3 x 2 cells, two distinct tiles.
//     row 0:  tile 1   blank     tile 1 flipped in x
//     row 1:  tile 2   tile 2 flipped in y   blank
const uint16_t BG_PALETTE[] = {31, 31 << 5};
const uint8_t BG_TILES[2 * 64] = {};
const uint16_t BG_TICKS[] = {1};
const uint16_t BG_MAP[] = {1, 0, 1 | FX, 2, 2 | FY, 0};
const TextureData BG_DATA{SpriteFormat::Bpp8, 24, 16, 2, 1, BG_PALETTE, BG_TILES, BG_TICKS, 0, nullptr,
                          TextureKind::Background, 2, BG_MAP};
Texture bgTexture = Texture::fromData("test/bg", BG_DATA);
Texture bgTexture2 = Texture::fromData("test/bg2", BG_DATA);

void noPixels(Canvas &) {}
Texture spriteTexture = Texture::procedural("test/bg_sprite", 16, 16, noPixels);

struct Shown; // below

// A tree rendered with the default layout (bottom screen at world y 256).
struct Scene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    Scene()
    {
        host_platform::reset();
        tree.setRoot(root);
    }
    Background2D &add(Background2D &b, Texture &t, Vector2 position, ImageLayer layer = ImageLayer::Front,
                      Screens screens = Screens::Top)
    {
        b.setTexture(&t);
        b.setScreens(screens);
        b.layer = layer == ImageLayer::Front ? "Front" : "Back"; // the standard plan's names
        b.position = position;
        root.addChild(b);
        return b;
    }
    Shown frame(Engine screen = Engine::Main, ImageLayer layer = ImageLayer::Front);
};

// What a layer shows: its cells from the window's first, and the fine scroll. An unturned
// layer is a ring (display_state.h): the window starts at the reference point's cell.
struct Shown
{
    uint16_t cells[IMAGE_MAP_CELLS][IMAGE_MAP_CELLS];
    int scrollX, scrollY; // unturned: the reference point's whole pixels within its cell
};

Shown shown(const DisplayState &d, Engine screen, ImageLayer layer)
{
    const ImageLayerState &l = d[screen].images[int(layer)];
    const int x = l.placement.refX >> 8, y = l.placement.refY >> 8;
    const int col0 = l.wrap ? x >> 3 : 0, row0 = l.wrap ? y >> 3 : 0;
    Shown out{};
    for (int r = 0; r < IMAGE_MAP_CELLS; r++)
        for (int c = 0; c < IMAGE_MAP_CELLS; c++)
            out.cells[r][c] = d[screen][layer].cells[(row0 + r) & 63][(col0 + c) & 63];
    out.scrollX = l.wrap ? x & 7 : x;
    out.scrollY = l.wrap ? y & 7 : y;
    return out;
}

bool blank(const uint16_t (&cells)[IMAGE_MAP_CELLS][IMAGE_MAP_CELLS])
{
    for (const auto &row : cells)
        for (uint16_t c : row)
            if (c)
                return false;
    return true;
}
bool blank(const ImageMap &m) { return blank(m.cells); }
bool blank(const Shown &s) { return blank(s.cells); }

Shown Scene::frame(Engine screen, ImageLayer layer)
{
    tree.propagate();
    renderer.build(root, layout, display);
    return shown(display, screen, layer);
}

} // namespace

// --- Baking ------------------------------------------------------------------------------------

TEST(background_art_keeps_each_distinct_tile_once_also_flipped)
{
    // 72x8: nine cells. 0-3: one pattern as it is and flipped in x, y and both;
    // 4 blank; 5 the pattern again; 6-8 all green (symmetric: equal to its flips).
    ArtImage img = image(72, 8);
    set(img, 0, 0, RED);       // cell 0: red top-left
    set(img, 8 + 7, 0, RED);   // cell 1: top-right   (flipped in x)
    set(img, 16 + 0, 7, RED);  // cell 2: bottom-left (flipped in y)
    set(img, 24 + 7, 7, RED);  // cell 3: bottom-right (both)
    set(img, 40, 0, RED);      // cell 5
    for (int x = 48; x < 72; x++)
        for (int y = 0; y < 8; y++)
            set(img, x, y, GREEN);
    BakedArt a;
    std::vector<std::string> errors, warnings;
    CHECK(bakeArt(img, "bg", "bg.png", a, errors, warnings));
    CHECK(a.background && a.format == SpriteFormat::Bpp8 && a.width == 72 && a.height == 8);
    CHECK(a.tileCount == 2 && a.tiles.size() == 2 * 64);
    CHECK((a.map == std::vector<uint16_t>{1, 1 | FX, 1 | FY, 1 | FX | FY, 0, 1, 2, 2, 2}));
    CHECK((a.palette == std::vector<uint16_t>{31, 31 << 5})); // red, green
    CHECK(a.tiles[0] == 1 && a.tiles[1] == 0);                // tile 1: red at (0, 0)
    CHECK(a.tiles[64] == 2 && a.tiles[127] == 2);             // tile 2: all green
}

TEST(background_art_is_padded_to_whole_cells)
{
    ArtImage img = image(70, 10, RED); // 9 x 2 cells; the last column and row partly padding
    BakedArt a;
    std::vector<std::string> errors, warnings;
    CHECK(bakeArt(img, "bg", "bg.png", a, errors, warnings));
    CHECK(a.cellsWide() == 9 && a.cellsHigh() == 2 && a.map.size() == 18);
    // Full red; red at the left 6 columns (x 64-69); top 2 rows (y 8-9); the corner.
    CHECK(a.tileCount == 4);
}

TEST(background_art_limits_and_warnings)
{
    std::vector<std::string> errors, warnings;
    BakedArt a;

    // 1225 distinct cells: each the two halves of a pair of 50 colours (a pair in
    // either order is the same tile, flipped).
    std::vector<Rgba> colours;
    for (int i = 0; i < 50; i++)
        colours.push_back(Rgba{uint8_t(i % 7 * 40), uint8_t(i / 7 * 36), 0, 255}); // distinct also in 15 bits
    ArtImage many = image(1225 * 8, 8);
    int cell = 0;
    for (int i = 0; i < 50; i++)
        for (int j = i + 1; j < 50; j++, cell++)
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++)
                    set(many, cell * 8 + x, y, x < 4 ? colours[size_t(i)] : colours[size_t(j)]);
    CHECK(!bakeArt(many, "bg", "many.png", a, errors, warnings));
    CHECK(errors.size() == 1 && errors[0].find("1225 distinct") != std::string::npos);

    errors.clear();
    CHECK(!bakeArt(image(80, 8), "bg", "empty.png", a, errors, warnings));
    CHECK(errors.size() == 1 && errors[0].find("fully transparent") != std::string::npos);

    errors.clear();
    ArtImage frames = image(80, 8, RED);
    frames.frames.push_back(frames.frames[0]);
    frames.durationsMs.push_back(100);
    CHECK(bakeArt(frames, "bg", "frames.png", a, errors, warnings));
    CHECK(warnings.size() == 1 && warnings[0].find("only the first") != std::string::npos);
    CHECK(a.frameCount == 1 && a.animations.empty());
}

TEST(background_art_cpp_has_the_map)
{
    BakedArt a;
    std::vector<std::string> errors, warnings;
    CHECK(bakeArt(image(80, 8, RED), "sky", "sky.png", a, errors, warnings));
    const std::string cpp = artToCpp({a});
    CHECK(cpp.find("dlArtMap0[]") != std::string::npos);
    CHECK(cpp.find("SpriteFormat::Bpp8, 80, 8, 1, 1,") != std::string::npos);
    CHECK(cpp.find("TextureKind::Background, 1, dlArtMap0};") != std::string::npos);
}

// --- Background2D and its texture ------------------------------------------------------------

TEST(background2d_takes_image_tiles_and_a_background_palette)
{
    Scene scene;
    Background2D b;
    scene.add(b, bgTexture, {0, 0});
    CHECK(host_platform::counters().imageTiles[0] == 2);
    CHECK(sprite_palettes::usedBackground(Engine::Main) == 1);
    CHECK(bgTexture.tiles(Engine::Main).value == 1); // the pool's first run starts after the blank tile
    scene.root.removeChild(b);
    CHECK(host_platform::counters().imageFrees[0] == 1);
    CHECK(sprite_palettes::usedBackground(Engine::Main) == 0);
}

TEST(background_and_sprite_textures_dont_mix)
{
    Background2D b;
    CHECK_PANICS(b.setTexture(&spriteTexture));
    Sprite2D s(&bgTexture);
    SceneTree tree;
    CHECK_PANICS(tree.setRoot(s));
    CHECK(bgTexture.users(Engine::Main) == 0);
}

TEST(background2d_registered_for_scene_files)
{
    const TypeInfo *t = registry::find("Background2D");
    CHECK(t && t->inherits(Node2D::TYPE));
    CHECK(t && t->findProperty("texture") && t->findProperty("texture")->type == PropType::Texture);
    CHECK(t && t->findProperty("layer") && t->findProperty("layer")->type == PropType::String); // a layer's name
    CHECK(t && t->findProperty("screens"));
}

// --- The renderer's window -----------------------------------------------------------------------

TEST(render_background_at_the_corner)
{
    Scene scene;
    Background2D b;
    scene.add(b, bgTexture, {0, 0});
    const Shown m = scene.frame();
    const int p = bgTexture.paletteSlot(Engine::Main), first = bgTexture.tiles(Engine::Main).value;
    CHECK(m.scrollX == 0 && m.scrollY == 0);
    CHECK(m.cells[0][0] == bgEntry(first, p));             // map tile 1 -> the run's first tile
    CHECK(m.cells[0][1] == 0);                             // blank cell
    CHECK(m.cells[0][2] == bgEntry(first, p, true));       // flipped in x
    CHECK(m.cells[1][0] == bgEntry(first + 1, p));         // map tile 2
    CHECK(m.cells[1][1] == bgEntry(first + 1, p, false, true));
    CHECK(m.cells[0][3] == 0 && m.cells[2][0] == 0);      // outside the image
    CHECK(blank(scene.display[Engine::Main][ImageLayer::Back]));
    CHECK(blank(scene.display[Engine::Sub][ImageLayer::Front]));

    // Still: the same window and version (nothing to copy); moved: a new version.
    const uint32_t version = scene.display[Engine::Main].images[0].version;
    scene.frame();
    CHECK(scene.display[Engine::Main].images[0].version == version);
    b.position = {1, 0};
    scene.frame();
    CHECK(scene.display[Engine::Main].images[0].version != version);
    CHECK(shown(scene.display, Engine::Main, ImageLayer(0)).scrollX == 7);

    // Within the same cells only the fine scroll changes: no new version.
    const uint32_t moved = scene.display[Engine::Main].images[0].version;
    b.position = {2, 0};
    scene.frame();
    CHECK(scene.display[Engine::Main].images[0].version == moved);
    CHECK(shown(scene.display, Engine::Main, ImageLayer(0)).scrollX == 6);
}

TEST(render_background_scrolls_by_cells_and_pixels)
{
    Scene scene;
    Background2D b;
    scene.add(b, bgTexture, {-5, -11}); // screen pixel (0, 0) shows image pixel (5, 11)
    const int first = bgTexture.tiles(Engine::Main).value;
    const Shown m = scene.frame();
    CHECK(m.scrollX == 5 && m.scrollY == 3);          // 11 = one row of cells + 3 pixels
    CHECK((m.cells[0][0] & 0x3FF) == first + 1);      // image cell (0, 1): tile 2
    CHECK(m.cells[1][0] == 0);                        // below the image

    // Near the right edge: the image's left column is the window's last (33rd) one.
    b.position = {250, 3};
    const Shown r = scene.frame();
    CHECK(r.scrollX == 6 && r.scrollY == 5);          // -250 = 32 cells left, + 6; -3 = 1 row up, + 5
    CHECK((r.cells[1][32] & 0x3FF) == first);         // image cell (0, 0)
    CHECK((r.cells[2][32] & 0x3FF) == first + 1);     // image cell (0, 1)
    CHECK(r.cells[1][31] == 0 && r.cells[0][32] == 0);
}

TEST(render_background_clipped_off_screen_and_on_the_bottom_screen)
{
    Scene scene;
    Background2D b;
    scene.add(b, bgTexture, {-24, 0}, ImageLayer::Back, Screens::Both); // just off the left edge
    CHECK(blank(scene.frame(Engine::Main, ImageLayer::Back)));

    b.position = {0, 256 + 8}; // 8 pixels down the bottom screen
    CHECK(blank(scene.frame(Engine::Main, ImageLayer::Back)));
    const Shown m = scene.frame(Engine::Sub, ImageLayer::Back);
    CHECK(m.scrollY == 0 && (m.cells[1][0] & 0x3FF) == bgTexture.tiles(Engine::Sub).value);
}

TEST(render_background_one_per_layer_and_screen)
{
    Scene scene;
    Background2D a, b, c;
    scene.add(a, bgTexture, {0, 0});
    scene.add(b, bgTexture2, {100, 0}); // same layer, also on screen: shown instead of a
    scene.add(c, bgTexture, {0, 0}, ImageLayer::Back);
    const Shown front = scene.frame();
    CHECK(front.scrollX == 4); // -100 = 13 cells left + 4 pixels: image column 0 is window column 13
    CHECK(front.cells[0][0] == 0 && (front.cells[0][13] & 0x3FF) == bgTexture2.tiles(Engine::Main).value);
    CHECK(scene.renderer.stats().hiddenBackgrounds[0] == 1);
    CHECK(!blank(scene.display[Engine::Main][ImageLayer::Back]));
}

// --- Drawing (PC host) ------------------------------------------------------------------------

TEST(soft_image_layers_scroll_flip_and_sit_behind_sprites)
{
    DisplayEmulator e;
    const uint16_t colours[] = {31, 31 << 5, 31 << 10}; // red, green, blue
    e.setBgExtPalette(Engine::Main, 3, 1, colours, 3);
    std::vector<uint8_t> tiles(2 * 64, 0);
    tiles[0] = 1;       // tile A: red at (0, 0)
    tiles[64 + 7] = 2;  // tile B: green at (7, 0)
    const int first = e.uploadImageTiles(Engine::Main, tiles.data(), 2);
    CHECK(first == 1 && e.imageTilesUsed(Engine::Main) == 3); // with the blank tile 0

    DisplayState d;
    ImageMap front, back;
    d[Engine::Main].images[int(ImageLayer::Front)].map = &front;
    d[Engine::Main].images[int(ImageLayer::Back)].map = &back;
    front.cells[0][0] = bgEntry(first, 3);
    front.cells[0][1] = bgEntry(first, 3, true); // A flipped: red at (15, 0)
    front.cells[1][0] = bgEntry(first, 3, false, true); // A flipped in y: red at (0, 15)
    back.cells[0][0] = bgEntry(first + 1, 3); // B: green at (7, 0)
    back.cells[0][2] = bgEntry(first + 1, 3);
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    e.render(d, top.data(), bottom.data());
    const uint32_t red = DisplayEmulator::toArgb(31), green = DisplayEmulator::toArgb(31 << 5);
    CHECK(top[0] == red && top[15] == red && top[15 * 256] == red);
    CHECK(top[7] == green);       // the back layer shows through the front's transparent pixels
    CHECK(top[23] == green);

    d[Engine::Main].images[int(ImageLayer::Back)].placement.refX = 3 << 8; // the window moves left by 3: B's green pixel at x 4
    e.render(d, top.data(), bottom.data());
    CHECK(top[4] == green && top[7] != green);

    // A sprite at the same place is in front of both layers.
    const uint16_t blue[] = {31 << 10};
    e.setExtPalette(Engine::Main, 1, 1, blue, 1);
    std::vector<uint8_t> spriteTile(64, 1);
    OamEntry &s = d[Engine::Main].sprites[0];
    s.width = s.height = 8;
    s.palette = 1;
    s.tiles = e.upload(Engine::Main, spriteTile.data(), 8, 8, SpriteFormat::Bpp8);
    d[Engine::Main].spriteCount = 1;
    e.render(d, top.data(), bottom.data());
    CHECK(top[0] == DisplayEmulator::toArgb(31 << 10));
}

// --- Draw order against the layers (13a) ---------------------------------------------------------

TEST(sprite_priority_comes_from_z_against_the_layers)
{
    // Back layer z 0, front layer z 10: a sprite at z 5 goes between them (priority 2),
    // at 10 or more in front of both (1), below 0 behind both (3).
    Scene scene;
    Background2D back, front;
    scene.add(back, bgTexture, {0, 0}, ImageLayer::Back);
    scene.add(front, bgTexture, {0, 0}, ImageLayer::Front).zIndex = 10;
    Sprite2D s(&spriteTexture);
    scene.root.addChild(s);
    s.position = {50, 50};
    const int expected[][2] = {{5, 2}, {10, 1}, {20, 1}, {0, 2}, {-1, 3}};
    for (const auto &e : expected)
    {
        s.zIndex = e[0];
        scene.frame();
        CHECK(scene.display[Engine::Main].spriteCount == 1);
        CHECK(scene.display[Engine::Main].sprites[0].priority == e[1]);
    }
    // Without layers, every sprite is in front: priority 1.
    scene.root.removeChild(back);
    scene.root.removeChild(front);
    s.zIndex = -5;
    scene.frame();
    CHECK(scene.display[Engine::Main].sprites[0].priority == 1);
}

TEST(z_adds_up_through_parents_unless_absolute)
{
    Scene scene;
    Background2D front;
    scene.add(front, bgTexture, {0, 0}).zIndex = 10;
    Node2D group;
    group.zIndex = 8;
    scene.root.addChild(group);
    Sprite2D s(&spriteTexture);
    s.position = {50, 50};
    s.zIndex = 3; // 8 + 3 = 11: in front of the layer
    group.addChild(s);
    scene.frame();
    CHECK(scene.display[Engine::Main].sprites[0].priority == 1);
    s.zAsRelative = false; // just 3: behind it
    scene.frame();
    CHECK(scene.display[Engine::Main].sprites[0].priority == 2);
}

TEST(y_sort_draws_lower_children_in_front)
{
    // Three sprites at equal z under a y-sorted node: OAM order (index 0 on top)
    // follows y, lowest on screen first, whatever the tree order.
    Scene scene;
    Node2D world;
    world.ySortEnabled = true;
    scene.root.addChild(world);
    Sprite2D a(&spriteTexture), b(&spriteTexture), c(&spriteTexture);
    a.position = {10, 80};
    b.position = {20, 40};
    c.position = {30, 60};
    for (Sprite2D *s : {&a, &b, &c})
        world.addChild(*s);
    scene.frame();
    const ScreenState &top = scene.display[Engine::Main];
    CHECK(top.spriteCount == 3);
    const int w = spriteTexture.width() / 2;
    CHECK(top.sprites[0].x == 10 - w); // a, lowest
    CHECK(top.sprites[1].x == 30 - w); // c
    CHECK(top.sprites[2].x == 20 - w); // b, highest

    // ySortOrigin moves where a node's "feet" are: b's now below a's.
    b.ySortOrigin = 50; // 40 + 50 = 90
    scene.frame();
    CHECK(top.sprites[0].x == 20 - w);

    // z still comes first.
    c.zIndex = 1;
    scene.frame();
    CHECK(top.sprites[0].x == 30 - w);
}

TEST(y_sort_keeps_tree_order_among_equal_ys)
{
    // Twenty sprites on four rows, in tree order mixed between the rows: each row comes out in tree
    // order (its x rising), the rows lowest first.
    Scene scene;
    Node2D world;
    world.ySortEnabled = true;
    scene.root.addChild(world);
    Sprite2D sprites[20] = {Sprite2D(&spriteTexture), Sprite2D(&spriteTexture), Sprite2D(&spriteTexture),
                            Sprite2D(&spriteTexture), Sprite2D(&spriteTexture), Sprite2D(&spriteTexture),
                            Sprite2D(&spriteTexture), Sprite2D(&spriteTexture), Sprite2D(&spriteTexture),
                            Sprite2D(&spriteTexture), Sprite2D(&spriteTexture), Sprite2D(&spriteTexture),
                            Sprite2D(&spriteTexture), Sprite2D(&spriteTexture), Sprite2D(&spriteTexture),
                            Sprite2D(&spriteTexture), Sprite2D(&spriteTexture), Sprite2D(&spriteTexture),
                            Sprite2D(&spriteTexture), Sprite2D(&spriteTexture)};
    const int rows[4] = {70, 30, 90, 50};
    for (int i = 0; i < 20; i++)
    {
        sprites[i].position = {fx12(10 + i * 10), fx12(rows[(i * 3) % 4])};
        world.addChild(sprites[i]);
    }
    scene.frame();
    const ScreenState &top = scene.display[Engine::Main];
    CHECK(top.spriteCount == 20);
    // OAM index 0 is in front: the lowest row (y 90) first; within a row, later in the tree in front.
    bool ordered = true;
    for (int k = 1; k < 20; k++)
    {
        const OamEntry &a = top.sprites[k - 1], &b = top.sprites[k];
        ordered = ordered && (a.y > b.y || (a.y == b.y && a.x > b.x));
    }
    CHECK(ordered);
}

// --- Turned and scaled layers (extended rotation) ---------------------------------------------

TEST(render_turned_background_gets_a_matrix_and_the_cells_it_needs)
{
    Scene scene;
    Background2D a;
    scene.add(a, bgTexture, {100, 50});
    a.scale = {2, 2}; // twice the size: the screen sees half as many image pixels per pixel
    scene.frame();
    const ImagePlacement &l = scene.display[Engine::Main].images[0].placement;
    const ImageMap *map = scene.display[Engine::Main].images[0].map;
    CHECK(l.pa == 128 && l.pb == 0 && l.pc == 0 && l.pd == 128);
    // Screen (0, 0) is image (-50, -25): outside, so the window starts at the image's cell 0
    // and the reference point is that far before it.
    CHECK(l.refX == -50 * 256 && l.refY == -25 * 256);
    CHECK(map->cols == 3 && map->rows == 2);
    CHECK((map->cells[0][0] & 0x3FF) == bgTexture.tiles(Engine::Main).value);

    a.rotation = 16384; // a half turn about its corner: it now hangs up and left of (100, 50)
    a.scale = {1, 1};
    scene.frame();
    CHECK(l.pa == -256 && l.pd == -256 && l.pb == 0 && l.pc == 0);
    CHECK(l.refX == 100 * 256 && l.refY == 50 * 256); // screen (0, 0) is image (100, 50)

    a.position = {-50, -50}; // turned away off the screen: not shown
    scene.frame();
    CHECK(scene.display[Engine::Main].images[0].map->cols == 0);
}

TEST(soft_turned_image_layer_samples_through_its_matrix)
{
    DisplayEmulator e;
    const uint16_t colours[] = {31}; // red
    e.setBgExtPalette(Engine::Main, 3, 1, colours, 1);
    std::vector<uint8_t> tiles(64, 0);
    tiles[0] = 1; // red at the tile's (0, 0)
    const int first = e.uploadImageTiles(Engine::Main, tiles.data(), 1);
    DisplayState d;
    ImageMap map;
    map.cols = map.rows = 1;
    map.cells[0][0] = bgEntry(first, 3);
    d[Engine::Main].images[0].map = &map;
    ImagePlacement &l = d[Engine::Main].images[0].placement;
    // Scaled up 4 times and mirrored in x, map pixel (0, 0) at screen (100, 20):
    // screen (x, y) shows map ((100 - x) / 4, (y - 20) / 4).
    l.pa = -64;
    l.pd = 64;
    l.refX = 100 * 64; // (100 << 8) / 4
    l.refY = -20 * 64;
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    e.render(d, top.data(), bottom.data());
    const uint32_t red = DisplayEmulator::toArgb(31);
    CHECK(top[20 * 256 + 100] == red && top[23 * 256 + 97] == red); // a 4x4 block, mirrored leftwards
    CHECK(top[20 * 256 + 101] != red && top[20 * 256 + 96] != red && top[24 * 256 + 100] != red);
    CHECK(top[19 * 256 + 100] != red); // above the map: nothing (wrap off)
}
