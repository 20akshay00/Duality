// Tests for tile sets, tile map data and TileMapLayer (13c, part 1): the cells the
// renderer puts in an image layer's window (tiles of 2 x 2 cells, flips), scrolling,
// map coordinates, which node gets a layer, and scene files.

#include "duality/asset_pipeline/maps/map_converter.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/canvas/map_changes.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/2d/map_chunk_cache.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/save/save.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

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
        return display[Engine::Main][layer];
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
    const int first = tsImage.tiles(Engine::Main).value, p = tsImage.paletteSlot(Engine::Main);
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
    CHECK(tsImage.users(Engine::Main) == 1);
    scene.root.removeChild(layer);
    CHECK(tsImage.users(Engine::Main) == 0);
}

TEST(tile_map_layer_scrolls_by_cells_and_pixels)
{
    Scene scene;
    TileMapLayer layer;
    layer.setMap(&mapData);
    layer.position = {-11, 0}; // 1 cell and 3 pixels to the left
    scene.root.addChild(layer);
    const ImageMap &m = scene.frame();
    const int first = tsImage.tiles(Engine::Main).value, p = tsImage.paletteSlot(Engine::Main);
    // An unturned layer is a ring: image cell (c, r) at map cell (c & 63, r & 63), and the
    // reference point is the screen's corner in the image, 11 pixels in.
    CHECK(m.cells[0][0] == 0 && m.cells[0][1] == bgEntry(first + 1, p)); // the map's cell column 1
    CHECK(scene.display[Engine::Main].images[int(ImageLayer::Back)].placement.refX == 11 << 8);
}

// --- Large maps through the ring (F8a) ------------------------------------------------

namespace {

// 100 x 80 tiles of 16 pixels (1600 x 1280: past the hardware map's 512), every cell
// different from its neighbours: both tiles, flips, empty cells.
constexpr int BIG_W = 100, BIG_H = 80;
const auto BIG_CELLS = [] {
    std::array<uint16_t, BIG_W * BIG_H> cells{};
    for (int y = 0; y < BIG_H; y++)
        for (int x = 0; x < BIG_W; x++)
            cells[size_t(y * BIG_W + x)] = (x + 2 * y) % 5 == 0 ? 0 : make((x * y) % 2, x % 3 == 0, y % 4 == 0);
    return cells;
}();
TileMapData bigMap("test/big_map", tileSet, BIG_W, BIG_H, BIG_CELLS.data());

} // namespace

TEST(tile_map_layer_scrolls_a_large_map_through_the_ring)
{
    Scene scene;
    TileMapLayer layer;
    layer.setMap(&bigMap);
    scene.root.addChild(layer);
    // What VRAM holds: changed only as a platform would, through imageMapCopy.
    uint16_t vram[IMAGE_MAP_CELLS][IMAGE_MAP_CELLS] = {};
    uint32_t vramVersion = 0;
    const ImageLayerState &state = scene.display[Engine::Main].images[int(ImageLayer::Back)];
    // Single steps each way and diagonally, a few pixels at a time; a jump; past the map's edges.
    const Vector2 path[] = {{0, 0},       {-3, 0},       {-8, 0},      {-16, -8},    {-17, -9},   {-60, -30},
                            {-52, -22},   {-44, -30},    {-300, -200}, {-292, -208}, {-284, -200}, {-1450, -1150},
                            {-1458, -1158}, {-1300, -1100}, {40, 30},  {32, 22},     {-3, -5}};
    int copies = 0;
    for (size_t step = 0; step < std::size(path); step++)
    {
        layer.position = path[step];
        const ImageMap &m = scene.frame();
        if (step == 5)
            continue; // a frame the platform never shows: the next copies the whole map
        const ImageMapCopy copy = imageMapCopy(state, vramVersion);
        for (int r = 0; r < IMAGE_MAP_CELLS; r++)
            for (int c = 0; c < IMAGE_MAP_CELLS; c++)
                if ((copy.rows >> r & 1) || (copy.cols >> c & 1))
                    vram[r][c] = m.cells[r][c];
        copies += copy.rows || copy.cols;
        vramVersion = state.version;
        CHECK(std::memcmp(vram, m.cells, sizeof vram) == 0);

        // The same as a renderer that never scrolled builds there.
        auto fresh = std::make_unique<Renderer>();
        auto freshDisplay = std::make_unique<DisplayState>();
        fresh->build(scene.root, scene.layout, *freshDisplay);
        CHECK(std::memcmp((*freshDisplay)[Engine::Main][ImageLayer::Back].cells, m.cells, sizeof vram) == 0);
        CHECK((*freshDisplay)[Engine::Main].images[int(ImageLayer::Back)].placement == state.placement);
    }
    CHECK(copies >= 14);
    // A step of a cell changes a column and nothing else: 64 entries to copy, not 25 rows.
    layer.position = {-11, -5}; // from (-3, -5): one cell right
    scene.frame();
    const ImageMapCopy one = imageMapCopy(state, state.changedSince);
    CHECK(one.rows == 0 && one.cols == ((uint64_t(1) << 0) | (uint64_t(1) << 33))); // image column 0 leaves, 33 enters
}

// --- Large maps streamed by chunks (F8b) ------------------------------------------------

namespace {

// The chunk file a fake card holds: the big map's cells as the converter lays them out.
std::vector<uint16_t> &fakeChunkFile()
{
    static std::vector<uint16_t> file;
    return file;
}
int fakeReads = 0;
bool readFakeChunks(uint32_t offset, void *to, int bytes)
{
    fakeReads++;
    if ((offset + uint32_t(bytes)) / 2 > fakeChunkFile().size())
        return false;
    std::memcpy(to, fakeChunkFile().data() + offset / 2, size_t(bytes));
    return true;
}

// The big map's twin, streamed, after 2 KB of some other map in the file.
uint8_t bigSlots[4 * 3] = {};
TileMapData bigStreamed("test/big_streamed", tileSet, BIG_W, BIG_H, map_chunks::BYTES, bigSlots);

void useFakeCard()
{
    MapLayer layer;
    layer.width = BIG_W;
    layer.height = BIG_H;
    layer.cells.assign(BIG_CELLS.begin(), BIG_CELLS.end());
    fakeChunkFile().assign(map_chunks::CELLS, 0);
    const std::vector<uint16_t> chunks = layerChunks(layer);
    fakeChunkFile().insert(fakeChunkFile().end(), chunks.begin(), chunks.end());
    MapChunkCache::instance().clear();
    MapChunkCache::instance().setReader(readFakeChunks);
    fakeReads = 0;
}

} // namespace

TEST(streamed_map_reads_the_same_cells_through_the_cache)
{
    useFakeCard();
    MapChunkCache &cache = MapChunkCache::instance();
    for (int y = -1; y <= BIG_H; y++)
        for (int x = -1; x <= BIG_W; x++)
            CHECK(bigStreamed.cell(x, y) == bigMap.cell(x, y));
    // 12 chunks, each read once, all as stalls (nothing prefetched them).
    CHECK(cache.stats().loads == 12 && cache.stats().stalls == 12 && cache.stats().used == 12 && fakeReads == 12);
    CHECK(bigStreamed.cell(99, 79) == bigMap.cell(99, 79) && fakeReads == 12);
}

TEST(map_chunk_cache_drops_the_chunk_used_longest_ago)
{
    useFakeCard();
    MapChunkCache &cache = MapChunkCache::instance();
    static_assert(DL_MAP_CHUNKS > 12, "the test map's chunks must fit");
    // Fill every slot: the 12 chunks of the map, then the rest by a second copy of the map
    // whose file holds the same chunks (one slot table per map).
    static uint8_t slots[DL_MAP_CHUNKS] = {};
    std::vector<uint16_t> &file = fakeChunkFile();
    const size_t base = file.size();
    file.resize(base + size_t(DL_MAP_CHUNKS) * map_chunks::CELLS, 7);
    {
        TileMapData filler("test/filler", tileSet, DL_MAP_CHUNKS * 32, 32, uint32_t(base * 2), slots);
        bigStreamed.cell(0, 0); // chunk 0 of the big map: frame 1
        cache.newFrame();
        for (int k = 0; k < DL_MAP_CHUNKS - 1; k++)
            CHECK(filler.cell(k * 32, 0) == 7); // frame 2: every slot used
        CHECK(cache.stats().used == DL_MAP_CHUNKS);
        cache.newFrame();
        CHECK(filler.cell((DL_MAP_CHUNKS - 1) * 32, 0) == 7); // full: drops the big map's chunk 0
        CHECK(bigSlots[0] == 0 && cache.stats().used == DL_MAP_CHUNKS);
        const int reads = fakeReads;
        CHECK(bigStreamed.cell(3, 3) == bigMap.cell(3, 3) && fakeReads == reads + 1); // read again
    }
    // A map that goes away leaves the cache.
    CHECK(cache.stats().used == 1);
}

TEST(streamed_map_scrolls_without_stalls)
{
    useFakeCard();
    Scene plain, streamed;
    TileMapLayer a, b;
    a.setMap(&bigMap);
    b.setMap(&bigStreamed);
    plain.root.addChild(a);
    streamed.root.addChild(b);
    // Steps, then a jump across the map: the renderer's prefetch loads what the window needs.
    const Vector2 path[] = {{0, 0}, {-8, 0}, {-60, -30}, {-300, -200}, {-292, -208}, {-1450, -1150}, {-1300, -1100}};
    for (const Vector2 p : path)
    {
        a.position = b.position = p;
        const ImageMap &ma = plain.frame();
        const ImageMap &mb = streamed.frame();
        CHECK(std::memcmp(ma.cells, mb.cells, sizeof ma.cells) == 0);
    }
    CHECK(MapChunkCache::instance().stats().stalls == 0 && MapChunkCache::instance().stats().loads > 0);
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
    bg.layer = "Back";
    TileMapLayer tiles;
    tiles.setMap(&mapData);
    scene.root.addChild(bg);
    scene.root.addChild(tiles); // later: it takes the layer
    const int first = tsImage.tiles(Engine::Main).value, p = tsImage.paletteSlot(Engine::Main);
    CHECK(scene.frame().cells[0][4] == 0); // the map's flipped tile 1, not the image's tile 5
    CHECK(scene.renderer.stats().hiddenBackgrounds[0] == 1);
    scene.root.removeChild(bg);
    scene.root.addChild(bg); // the background last now: it wins
    const int bgFirst = bgImage.tiles(Engine::Main).value, bgPalette = bgImage.paletteSlot(Engine::Main);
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

// --- Animations and custom data (13c, part 3) ------------------------------------------

namespace {

// Tile 0 shows tile 0 for 2 frames, then tile 1 for 3 (a period of 5).
const TileAnimationFrame BLINK[] = {{0, 2}, {1, 3}};
const TileAnimation ANIMATIONS[] = {{0, 2, 5, BLINK}};
// Custom data for the two tiles: "damage" (int), "kind" (string), "solid" (bool), "speed" (fx12, raw).
const int32_t DAMAGE[] = {0, 3};
const char *const KIND[] = {"grass", "spikes"};
const int32_t SOLID[] = {1, 0};
const int32_t SPEED[] = {4096, 6144};
const TileCustomDataLayer CUSTOM[] = {{"damage", core::hashName("damage"), CustomDataType::Int, DAMAGE, nullptr},
                                 {"kind", core::hashName("kind"), CustomDataType::String, nullptr, KIND},
                                 {"solid", core::hashName("solid"), CustomDataType::Bool, SOLID, nullptr},
                                 {"speed", core::hashName("speed"), CustomDataType::Fx12, SPEED, nullptr}};
TileSet animatedSet("test/animated", tsImage, 16, 2, 2,
                    TileSetTables{.animations = ANIMATIONS, .animationCount = 1, .customData = CUSTOM, .customDataCount = 4});
const uint16_t ONE_CELL[] = {make(0), make(1)};
TileMapData animatedMap("test/animated_map", animatedSet, 2, 1, ONE_CELL);

} // namespace

TEST(tile_animation_swaps_the_tile_a_cell_shows)
{
    CHECK(animatedSet.shownTile(0, 0) == 0 && animatedSet.shownTile(0, 1) == 0);
    CHECK(animatedSet.shownTile(0, 2) == 1 && animatedSet.shownTile(0, 4) == 1 && animatedSet.shownTile(0, 5) == 0);
    CHECK(animatedSet.shownTile(1, 3) == 1); // not animated
    // The step: when the animations last changed.
    CHECK(animatedSet.lastAnimationChange(1) == 0 && animatedSet.lastAnimationChange(3) == 2 && animatedSet.lastAnimationChange(6) == 5);
    CHECK(tileSet.lastAnimationChange(123) == 0);

    Scene scene;
    TileMapLayer layer;
    layer.setMap(&animatedMap);
    scene.root.addChild(layer);
    const int first = tsImage.tiles(Engine::Main).value, p = tsImage.paletteSlot(Engine::Main);
    auto entry = [&](int n) { return bgEntry(first + n - 1, p, false, false); };

    // The renderer's clock counts builds: frame 1 shows tile 0, frames 2-4 tile 1.
    const ImageMap &a = scene.frame();
    CHECK(a.cells[0][0] == entry(1) && a.cells[0][1] == entry(2));
    const uint32_t v1 = scene.display[Engine::Main].images[int(ImageLayer::Back)].version;
    const ImageMap &b = scene.frame();
    CHECK(b.cells[0][0] == entry(5) && b.cells[0][1] == 0); // tile 0 now shows tile 1 (its top-right is blank)
    const uint32_t v2 = scene.display[Engine::Main].images[int(ImageLayer::Back)].version;
    scene.frame();
    CHECK(scene.display[Engine::Main].images[int(ImageLayer::Back)].version == v2); // no change: no rebuild
    CHECK(v2 != v1);
}

TEST(tile_animation_draws_only_the_animated_tiles_again)
{
    // Animated tiles in the first and the last row of tiles, one of them flipped; the middle row has none.
    static const uint16_t cells[] = {make(0), make(1), make(1), 0, make(1, true), make(0, true, true)};
    static TileMapData map("test/animated_rows", animatedSet, 2, 3, cells);
    Scene scene;
    TileMapLayer layer;
    layer.setMap(&map);
    scene.root.addChild(layer);
    const int first = tsImage.tiles(Engine::Main).value, p = tsImage.paletteSlot(Engine::Main);
    const ImageLayerState &state = scene.display[Engine::Main].images[int(ImageLayer::Back)];
    uint32_t seen = 0;
    int steps = 0;
    for (uint32_t clock = 1; clock <= 12; clock++) // the renderer's clock counts builds
    {
        const ImageMap &m = scene.frame();
        for (int r = 0; r < 6; r++)
            for (int c = 0; c < 4; c++)
            {
                const uint16_t cell = cells[r / 2 * 2 + c / 2];
                const bool fx = cell & tile_cell::FLIP_X, fy = cell & tile_cell::FLIP_Y;
                const int tile = cell ? animatedSet.shownTile(tile_cell::tile(cell), clock) : -1;
                const int n = tile < 0 ? 0 : animatedSet.cell(tile, fx ? 1 - c % 2 : c % 2, fy ? 1 - r % 2 : r % 2);
                CHECK(m.cells[r][c] == (n ? bgEntry(first + n - 1, p, fx, fy) : 0));
            }
        const bool step = clock > 1 && animatedSet.lastAnimationChange(clock) == clock;
        if (step)
        {
            steps++;
            CHECK(imageMapCopy(state, seen).rows == 0b110011 && imageMapCopy(state, seen).cols == 0);
        }
        else if (clock > 1)
            CHECK(state.version == seen);
        seen = state.version;
    }
    CHECK(steps == 5); // at 2, 5, 7, 10 and 12
}

TEST(tile_data_reads_custom_data)
{
    Scene scene;
    TileMapLayer layer;
    layer.setMap(&animatedMap);
    scene.root.addChild(layer);
    TileData grass = layer.cellTileData({0, 0}), spikes = layer.cellTileData({1, 0});
    CHECK(grass.valid() && grass.tile() == 0 && spikes.tile() == 1);
    CHECK(grass.customInt("damage") == 0 && spikes.customInt("damage") == 3);
    CHECK(std::string(spikes.customString("kind")) == "spikes" && grass.customBool("solid") && !spikes.customBool("solid"));
    CHECK(grass.customFx12("speed") == 1 && spikes.customFx12("speed") == 1.5_fx);
    CHECK(spikes.hasCustomData("kind") && !spikes.hasCustomData("colour"));
    // Outside the map: invalid, and every value 0.
    TileData none = layer.cellTileData({5, 5});
    CHECK(!none.valid() && none.customInt("damage") == 0 && std::string(none.customString("kind")).empty());
    // A missing layer, or the wrong type, panics.
    CHECK_PANICS(spikes.customInt("damge"));
    CHECK_PANICS(spikes.customInt("kind"));
    CHECK_PANICS(spikes.customFx12("damage"));
}

// --- Maps that change (E7a) -------------------------------------------------------------

namespace {

// Checks that the window holds what a renderer that starts now would build.
void checkSameAsFresh(Scene &scene, const ImageMap &m)
{
    auto fresh = std::make_unique<Renderer>();
    auto display = std::make_unique<DisplayState>();
    fresh->build(scene.root, scene.layout, *display);
    CHECK(std::memcmp((*display)[Engine::Main][ImageLayer::Back].cells, m.cells, sizeof m.cells) == 0);
}

} // namespace

TEST(changeable_layer_changes_its_own_copy_of_the_map)
{
    Scene scene;
    TileMapLayer layer, other;
    layer.changeableCells = true;
    layer.setMap(&mapData);
    other.setMap(&mapData);
    scene.root.addChild(layer);
    scene.root.addChild(other);
    CHECK(layer.setCell({1, 0}, 1, true) && layer.cellTile({1, 0}) == 1 && layer.cellFlipX({1, 0}));
    CHECK(layer.eraseCell({0, 0}) && layer.cellTile({0, 0}) == -1);
    CHECK(!layer.setCell({3, 0}, 0) && !layer.eraseCell({0, -1})); // outside: nothing happens
    CHECK(other.cellTile({1, 0}) == -1 && mapData.cell(0, 0) == make(0));
    CHECK(TileMapData::find("test/map") == &mapData && std::strcmp(layer.map()->name(), "test/map") == 0);
    CHECK_PANICS(layer.setCell({0, 0}, 2)); // the set has tiles 0 and 1
    CHECK_PANICS(other.setCell({0, 0}, 0)); // not changeable
    // Out of the tree and back: it keeps its changes. Another map starts afresh.
    scene.root.removeChild(layer);
    scene.root.addChild(layer);
    CHECK(layer.cellTile({1, 0}) == 1);
    layer.setMap(nullptr);
    layer.setMap(&mapData);
    CHECK(layer.cellTile({1, 0}) == -1);
}

TEST(changed_cells_are_drawn_without_rebuilding_the_window)
{
    Scene scene;
    TileMapLayer layer;
    layer.changeableCells = true;
    layer.setMap(&bigMap);
    scene.root.addChild(layer);
    scene.frame();
    const ImageLayerState &state = scene.display[Engine::Main].images[int(ImageLayer::Back)];
    uint32_t seen = state.version;

    layer.setCell({2, 3}, 1, false, true); // image rows 6 and 7
    checkSameAsFresh(scene, scene.frame());
    CHECK(imageMapCopy(state, seen).rows == (uint64_t(3) << 6) && imageMapCopy(state, seen).cols == 0);
    seen = state.version;
    layer.setCell({2, 3}, 1, false, true); // the same again
    layer.setCell({90, 70}, 0);            // out of view
    scene.frame();
    CHECK(state.version == seen);

    // A change with a scroll in the same frame; a rectangle half out of view; more changes than are listed.
    layer.position = {-20, -9};
    layer.eraseCell({3, 1});
    layer.setCell({17, 5}, 0); // in the column entering
    checkSameAsFresh(scene, scene.frame());
    layer.fillCells({-4, 10}, 9, 200, 0);
    CHECK(layer.cellTile({4, 79}) == 0 && layer.cellTile({0, 10}) == 0);
    checkSameAsFresh(scene, scene.frame());
    for (int i = 0; i < CellChanges::CAPACITY + 5; i++)
        layer.setCell({1 + i % 14, 1 + i / 14}, i % 2, true);
    checkSameAsFresh(scene, scene.frame());

    // Turned, and repeated across the map.
    layer.rotation = 5461;
    scene.frame();
    layer.eraseCell({4, 4});
    checkSameAsFresh(scene, scene.frame());
    layer.rotation = 0;
    layer.repeat = true;
    scene.frame();
    layer.setCell({4, 4}, 1);
    checkSameAsFresh(scene, scene.frame());
}

TEST(empty_map_made_in_code)
{
    Scene scene;
    TileMapLayer layer;
    layer.changeableCells = true;
    layer.setMap(&mapData);
    scene.root.addChild(layer);
    scene.frame();
    layer.makeEmptyMap(40, 30);
    CHECK(layer.map()->width() == 40 && layer.map()->height() == 30 && layer.cellTile({0, 0}) == -1);
    layer.setCell({12, 9}, 0);
    checkSameAsFresh(scene, scene.frame());
    const size_t used = scene.tree.sceneMemory().used();
    layer.makeEmptyMap(30, 40); // as many cells: the same memory
    CHECK(scene.tree.sceneMemory().used() == used && layer.cellTile({12, 9}) == -1);
    checkSameAsFresh(scene, scene.frame());
    CHECK_PANICS(layer.makeEmptyMap(1000, 1000));
}

// --- Streamed maps that change, and saving changes (E7b) --------------------------------

namespace {

struct Mine
{
    MapChanges<40> cells;
    int gold = 0;
};
DL_SAVE(Mine, cells, gold)

struct SmallMine // the same save, read by a game whose MapChanges is smaller
{
    MapChanges<2> cells;
};
DL_SAVE_AS(SmallMine, "Mine", cells)

} // namespace

TEST(streamed_map_changes_like_one_in_ram)
{
    useFakeCard();
    Scene plain, streamed;
    TileMapLayer a, b, untouched;
    a.changeableCells = b.changeableCells = true;
    a.setMap(&bigMap);
    b.setMap(&bigStreamed);
    untouched.setMap(&bigStreamed);
    plain.root.addChild(a);
    streamed.root.addChild(untouched);
    streamed.root.addChild(b); // later: it takes the screen's layer
    // Digging in view, across a chunk's edge and far away, while the camera moves off and back.
    const Vector2 path[] = {{0, 0}, {-8, 0}, {-400, -400}, {-408, -400}, {-1300, -1100}, {-400, -400}, {0, 0}};
    int step = 0;
    for (const Vector2 p : path)
    {
        a.position = b.position = p;
        const int col = -p.x.floorToInt() / 16, row = -p.y.floorToInt() / 16;
        for (TileMapLayer *layer : {&a, &b})
        {
            CHECK(layer->eraseCell({col + 3, row + 2}));
            CHECK(layer->setCell({col + 7, row + 7}, step % 2, true, step % 3 == 0));
            CHECK(layer->fillCells({col + 5, row + 4}, 4, 3, 1));
            CHECK(layer->setCell({99 - step, 79}, 0));
            CHECK(!layer->setCell({100, 0}, 0));
        }
        const ImageMap &ma = plain.frame();
        const ImageMap &mb = streamed.frame();
        CHECK(std::memcmp(ma.cells, mb.cells, sizeof ma.cells) == 0);
        checkSameAsFresh(streamed, mb);
        step++;
    }
    for (int y = 0; y < BIG_H; y++)
        for (int x = 0; x < BIG_W; x++)
        {
            CHECK(b.map()->cell(x, y) == a.map()->cell(x, y));
            CHECK(untouched.map()->cell(x, y) == bigMap.cell(x, y)); // the map itself, through the same card
        }
    // Out of the tree and back: it keeps its changes. Another map starts afresh.
    streamed.root.removeChild(b);
    streamed.root.addChild(b);
    CHECK(b.cellTile({3, 2}) == -1);
    b.setMap(&mapData);
    b.setMap(&bigStreamed);
    CHECK(b.map()->cell(3, 2) == bigMap.cell(3, 2));
    // An empty map made from a streamed one's tile set is in RAM.
    b.makeEmptyMap(10, 10);
    CHECK(!b.map()->streamed() && b.setCell({9, 9}, 1) && b.cellTile({9, 9}) == 1 && b.cellTile({3, 2}) == -1);
}

TEST(changed_cell_of_a_streamed_map_is_read_without_the_card)
{
    useFakeCard();
    Scene scene;
    TileMapLayer layer;
    layer.changeableCells = true;
    layer.setMap(&bigStreamed);
    scene.root.addChild(layer);
    CHECK(layer.setCell({70, 40}, 1, true) && layer.cellTile({70, 40}) == 1 && layer.cellFlipX({70, 40}));
    CHECK(fakeReads == 0);
    CHECK(layer.map()->cell(71, 40) == bigMap.cell(71, 40) && fakeReads == 1); // its neighbour isn't known
    CHECK(layer.cellTile({70, 40}) == 1 && fakeReads == 1);
}

TEST(streamed_map_holds_a_limited_number_of_changes)
{
    useFakeCard();
    Scene scene;
    TileMapLayer layer;
    layer.changeableCells = true;
    layer.setMap(&bigStreamed);
    scene.root.addChild(layer);
    // Writing the tile a loaded cell has takes no room.
    for (int x = 0; x < BIG_W; x++)
        CHECK(layer.setCell({x, 1}, layer.cellTile({x, 1}), layer.cellFlipX({x, 1}), layer.cellFlipY({x, 1})));
    int changed = 0;
    layer.forEachChangedCell([&](MapCell, int) { changed++; });
    CHECK(changed == 0);

    static_assert(DL_CHANGED_CELLS < BIG_W * BIG_H);
    CHECK(!layer.fillCells({0, 0}, BIG_W, BIG_H, 1)); // more than fit
    layer.forEachChangedCell([&](MapCell cell, int tile) {
        changed++;
        CHECK(tile == 1 && layer.cellTile(cell) == 1);
    });
    CHECK(changed == DL_CHANGED_CELLS);
    const MapCell last{BIG_W - 1, BIG_H - 1};
    const uint16_t before = layer.map()->cell(last.x, last.y);
    CHECK(!layer.setCell(last, 0, true, true) && layer.map()->cell(last.x, last.y) == before);
    CHECK(layer.eraseCell({0, 0}) && layer.cellTile({0, 0}) == -1); // one already changed can change again
}

TEST(map_changes_go_through_a_save)
{
    useFakeCard();
    for (const TileMapData *map : {&bigMap, &bigStreamed})
    {
        Mine mine;
        mine.gold = 7;
        static uint8_t file[DL_SAVE_BYTES];
        int bytes = 0;
        {
            Scene scene;
            TileMapLayer layer;
            layer.changeableCells = true;
            layer.setMap(map);
            scene.root.addChild(layer);
            CHECK(!layer.restoreChanges(mine.cells)); // nothing stored yet
            CHECK(layer.storeChanges(mine.cells) && mine.cells.count() == 0);
            layer.eraseCell({1, 0});
            layer.setCell({99, 79}, layer.cellTile({99, 79}) == 1 ? 0 : 1, true);
            layer.setCell({33, 40}, layer.cellTile({33, 40}) == 1 ? 0 : 1, false, true);
            CHECK(layer.storeChanges(mine.cells) && mine.cells.count() == 3);
            bytes = save::encode(dlSaveType(&mine), &mine, file);
            // More than fit: what was stored stays.
            layer.fillCells({40, 10}, 10, 10, 1);
            CHECK(!layer.storeChanges(mine.cells) && mine.cells.count() == 3);
        }
        Mine loaded;
        CHECK(save::decode(dlSaveType(&loaded), &loaded, file, bytes) == save::Result::Loaded);
        CHECK(loaded.gold == 7 && loaded.cells.count() == 3);
        const Mine copied = loaded; // a copy holds its own cells
        loaded.cells.clear();
        Scene scene;
        TileMapLayer layer, other;
        layer.changeableCells = other.changeableCells = true;
        layer.setMap(map);
        other.setMap(&mapData);
        scene.root.addChild(other);
        scene.root.addChild(layer);
        scene.frame();
        CHECK(layer.restoreChanges(copied.cells));
        checkSameAsFresh(scene, scene.frame());
        CHECK(layer.cellTile({1, 0}) == -1 && layer.cellFlipX({99, 79}) && layer.cellFlipY({33, 40}));
        CHECK(layer.map()->cell(2, 0) == map->cell(2, 0));
        CHECK(!other.restoreChanges(copied.cells)); // another map's
        // A smaller MapChanges takes what fits.
        SmallMine small;
        CHECK(save::decode(dlSaveType(&small), &small, file, bytes) == save::Result::Loaded && small.cells.count() == 2);
    }
}

// A reader's number from one map means nothing listed to a map made later, whatever its address.
TEST(cell_changes_of_a_new_map_are_all_unknown_to_an_old_reader)
{
    CellChanges first;
    first.add({0, 0, 1, 1});
    const uint32_t seen = first.latest();
    CHECK(first.knownSince(seen));
    CellChanges second;
    CHECK(!second.knownSince(seen) && second.knownSince(second.latest()));
}
