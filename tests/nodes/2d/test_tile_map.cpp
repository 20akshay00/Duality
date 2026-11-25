// Tests for tile sets, tile map data and TileMapLayer (13c, part 1): the cells the
// renderer puts in an image layer's window (tiles of 2 x 2 cells, flips), scrolling,
// map coordinates, which node gets a layer, and scene files.

#include "duality/nodes/2d/tile_map_layer.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/tile_map.h"
#include "duality/tools/scene_converter.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

constexpr uint16_t FX = 1 << 10, FY = 1 << 11; // map entry flips

// A tile set of two 16x16 tiles side by side: its image is 32x16, 4 x 2 cells.
//     tile 0: cells 1 2 / 3 4          tile 1: cells 5 (blank) / 6 7
const uint16_t TS_PALETTE[] = {31};
const uint8_t TS_TILES[7 * 64] = {};
const uint16_t TS_TICKS[] = {1};
const uint16_t TS_MAP[] = {1, 2, 5, 0,
                           3, 4, 6, 7};
const TextureData TS_DATA{SpriteFormat::Bpp8, 32, 16, 1, 1, TS_PALETTE, TS_TILES, TS_TICKS, 0, nullptr,
                          TextureKind::Background, 7, TS_MAP};
Texture tsImage = Texture::fromData("test/tiles_image", TS_DATA);
TileSet tileSet("test/tiles", tsImage, 16, 2, 2);

// A 3 x 2 map:   tile 0 | empty | tile 1 flipped in x
//                tile 0 flipped in y | tile 1 | empty
using tile_cell::make;
const uint16_t MAP_CELLS[] = {make(0), 0, make(1, true),
                              make(0, false, true), make(1), 0};
TileMapData mapData("test/map", tileSet, 3, 2, MAP_CELLS);

const TextureData BG_DATA{SpriteFormat::Bpp8, 32, 16, 1, 1, TS_PALETTE, TS_TILES, TS_TICKS, 0, nullptr,
                          TextureKind::Background, 7, TS_MAP};
Texture bgImage = Texture::fromData("test/tiles_bg", BG_DATA);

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
    const ImageMap &frame(ImageLayer layer = ImageLayer::Back)
    {
        tree.propagate();
        renderer.build(root, layout, display);
        return display[Screen::Top][layer];
    }
};

} // namespace

TEST(tile_map_layer_fills_the_window_from_its_tiles)
{
    Scene scene;
    TileMapLayer layer;
    layer.setMap(&mapData);
    scene.root.addChild(layer);
    const ImageMap &m = scene.frame();
    const int first = tsImage.tiles(Screen::Top).value, p = tsImage.paletteSlot(Screen::Top);
    auto entry = [&](int n, bool fx = false, bool fy = false) { return bgEntry(first + n - 1, p, fx, fy); };

    // Row 0: tile 0's top cells; the empty tile; tile 1 flipped in x: its cells
    // swapped (the blank one first) and each flipped.
    CHECK(m.cells[0][0] == entry(1) && m.cells[0][1] == entry(2));
    CHECK(m.cells[0][2] == 0 && m.cells[0][3] == 0);
    CHECK(m.cells[0][4] == 0 && m.cells[0][5] == entry(5, true));
    // Row 1: their bottom cells.
    CHECK(m.cells[1][0] == entry(3) && m.cells[1][1] == entry(4));
    CHECK(m.cells[1][4] == entry(7, true) && m.cells[1][5] == entry(6, true));
    // Row 2: tile 0 flipped in y (its bottom cells first, flipped); tile 1.
    CHECK(m.cells[2][0] == entry(3, false, true) && m.cells[2][1] == entry(4, false, true));
    CHECK(m.cells[2][2] == entry(5) && m.cells[2][3] == 0);
    // Beyond the map: blank.
    CHECK(m.cells[0][6] == 0 && m.cells[4][0] == 0);
    CHECK(tsImage.users(Screen::Top) == 1);
    scene.root.removeChild(layer);
    CHECK(tsImage.users(Screen::Top) == 0);
}

TEST(tile_map_layer_scrolls_by_cells_and_pixels)
{
    Scene scene;
    TileMapLayer layer;
    layer.setMap(&mapData);
    layer.position = {-11, 0}; // 1 cell and 3 pixels to the left
    scene.root.addChild(layer);
    const ImageMap &m = scene.frame();
    const int first = tsImage.tiles(Screen::Top).value, p = tsImage.paletteSlot(Screen::Top);
    CHECK(m.cells[0][0] == bgEntry(first + 1, p)); // the map's cell column 1
    CHECK(scene.display[Screen::Top].images[int(ImageLayer::Back)].scrollX == 3);
}

TEST(tile_map_coordinates)
{
    Scene scene;
    Node2D parent;
    parent.position = {100, 0};
    TileMapLayer layer;
    layer.setMap(&mapData);
    layer.position = {20, 10};
    scene.root.addChild(parent);
    parent.addChild(layer);
    CHECK((layer.localToMap({17, 3}) == MapCell{1, 0}));
    CHECK((layer.localToMap({-1, -1}) == MapCell{-1, -1})); // floor, not truncation
    CHECK((layer.mapToLocal({1, 1}) == Vector2{24, 24}));
    CHECK((layer.worldToMap({120 + 33, 10 + 17}) == MapCell{2, 1}));
    CHECK(layer.cellTile({2, 0}) == 1 && layer.cellFlipX({2, 0}) && !layer.cellFlipY({2, 0}));
    CHECK(layer.cellTile({1, 0}) == -1 && layer.cellTile({5, 5}) == -1);
    CHECK(layer.cellFlipY({0, 1}));
}

TEST(tile_layer_and_background_share_a_layer_by_tree_order)
{
    Scene scene;
    Background2D bg;
    bg.setTexture(&bgImage);
    bg.layer = ImageLayer::Back;
    TileMapLayer tiles;
    tiles.setMap(&mapData);
    scene.root.addChild(bg);
    scene.root.addChild(tiles); // later: it takes the layer
    const int first = tsImage.tiles(Screen::Top).value, p = tsImage.paletteSlot(Screen::Top);
    CHECK(scene.frame().cells[0][4] == 0); // the map's flipped tile 1, not the image's tile 5
    CHECK(scene.renderer.stats().hiddenBackgrounds[0] == 1);
    scene.root.removeChild(bg);
    scene.root.addChild(bg); // the background last now: it wins
    const int bgFirst = bgImage.tiles(Screen::Top).value, bgPalette = bgImage.paletteSlot(Screen::Top);
    CHECK(scene.frame().cells[0][2] == bgEntry(bgFirst + 4, bgPalette));
    (void)first;
    (void)p;
}

TEST(tile_map_layer_in_scene_files)
{
    ConvertResult r = convertScene(R"({ "nodes": [
        { "name": "root", "type": "Node2D" },
        { "name": "ground", "type": "TileMapLayer", "parent": ".",
          "props": { "map": "test/map", "layer": "Front", "screens": "Both" } } ] })");
    CHECK(r.ok());
    ConvertResult bad = convertScene(R"({ "nodes": [ { "name": "g", "type": "TileMapLayer",
        "props": { "map": "test/mpa" } } ] })", {}, {}, {}, {}, {"level1/ground"});
    CHECK(!bad.ok());
}
