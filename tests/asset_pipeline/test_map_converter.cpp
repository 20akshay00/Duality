// Tests for the map converter (13c): Tiled's JSON maps and tile sets
// (tests/data/maps, written by a script as Tiled writes them) into tile sets
// (animations, custom data), layer data and a scene (tile layers, objects); and the
// errors for what the DS can't show.

#include "duality/asset_pipeline/maps/map_converter.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/2d/map_chunk_cache.h"
#include "duality/render/2d/tile_map_data.h"
#include "tests/check.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

// The root of the test's "coin" scene: properties the map's objects set.
class MapCoin : public Node2D
{
    DL_NODE(MapCoin, Node2D)

public:
    int value = 1;
    Color tint;
    NodeRef<Node2D> target;
};
DL_TYPE(MapCoin, DL_FIELD(value), DL_FIELD(tint), DL_FIELD(target));

namespace {

const std::string ROOT = "tests/data/maps";

bool hasError(const std::vector<std::string> &errors, const std::string &part)
{
    for (const std::string &e : errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

// A map file of our own in a scratch folder next to the test data's tile set.
std::string writeMap(const std::string &name, const std::string &json)
{
    const std::string dir = "build/tests/maps";
    std::filesystem::create_directories(dir);
    std::filesystem::copy_file(ROOT + "/tiles.tsj", dir + "/tiles.tsj", std::filesystem::copy_options::overwrite_existing);
    std::filesystem::copy_file(ROOT + "/tiles.png", dir + "/tiles.png", std::filesystem::copy_options::overwrite_existing);
    std::ofstream(dir + "/" + name + ".tmj") << json;
    return dir + "/" + name + ".tmj";
}

std::string mapJson(const std::string &layers, const std::string &extra = "")
{
    return R"({ "width": 2, "height": 1, "tilewidth": 16, "tileheight": 16, "orientation": "orthogonal",
                "tilesets": [ { "firstgid": 1, "source": "tiles.tsj" } ], )" + extra + R"( "layers": [ )" + layers + " ] }";
}

} // namespace

TEST(map_files_and_names)
{
    const std::vector<std::string> files = findMapFiles(ROOT);
    CHECK(files.size() == 1 && files[0] == ROOT + "/level.tmj");
    CHECK(mapName(ROOT, files[0]) == "level");
    std::vector<std::string> errors;
    const std::vector<std::string> names = mapLayerNames(ROOT, errors);
    CHECK(errors.empty() && names.size() == 2 && names[0] == "level/ground" && names[1] == "level/deco");
}

TEST(map_converts_tiles_layers_and_flips)
{
    std::vector<MapTileSet> sets;
    std::vector<std::string> errors, warnings;
    ConvertedMap m;
    CHECK(convertMapFile(ROOT, ROOT + "/level.tmj", m, sets, errors, warnings));
    CHECK(errors.empty());
    CHECK(sets.size() == 1 && sets[0].name == "tiles" && sets[0].tileSize == 16 && sets[0].columns == 4 &&
          sets[0].tileCount == 12);
    CHECK(sets[0].image.background && sets[0].image.width == 64 && sets[0].image.height == 48);

    // The tile set's animation (water: tiles 6 and 8, 400 ms = 24 frames each) and
    // custom data layers, in the order they first appear.
    const MapTileSet &set = sets[0];
    CHECK(set.animations.size() == 1 && set.animations[0].tile == 6 && set.animations[0].frames.size() == 2);
    CHECK(set.animations[0].frames[1].tile == 8 && set.animations[0].frames[1].duration == 24);
    CHECK(set.customData.size() == 3 && set.customData[0].name == "kind" && set.customData[1].name == "solid" &&
          set.customData[2].name == "oneWay");
    CHECK(set.customData[0].type == CustomDataType::String && set.customData[0].strings[2] == "stone" &&
          set.customData[0].strings[5].empty());
    CHECK(set.customData[1].type == CustomDataType::Bool && set.customData[1].values[0] == 1 &&
          set.customData[1].values[3] == 0);

    // Collision shapes (13d), in 1/16 px: tiles 0-2 a full box, the plank (tile 3)
    // its top 6 px, one-way (its tile's oneWay property), the slope (tile 9) a triangle.
    CHECK(set.firstShape.size() == 13 && set.collision.size() == 5);
    CHECK(set.firstShape[0] == 0 && set.firstShape[4] == 4 && set.firstShape[9] == 4 && set.firstShape[10] == 5);
    const MapTileCollisionShape &plank = set.collision[3], &slope = set.collision[4];
    CHECK(set.collision[0].box && !set.collision[0].oneWay && set.collision[0].points.size() == 4);
    // Tile 2's box has the shape property "area": it blocks nothing.
    CHECK(set.collision[2].area && !set.collision[1].area && !plank.area);
    CHECK(plank.box && plank.oneWay && plank.points[2] == (std::array<int, 2>{256, 96}));
    CHECK(!slope.box && slope.points.size() == 3 && slope.points[0] == (std::array<int, 2>{0, 256}));
    CHECK(sets[0].image.name == "tiles/image");

    CHECK(m.name == "level" && m.layers.size() == 2);
    const MapLayer &ground = m.layers[0], &deco = m.layers[1];
    CHECK(ground.name == "level/ground" && !ground.front && ground.width == 6 && ground.height == 4);
    CHECK(deco.name == "level/deco" && deco.front && deco.zIndex == 5 && deco.screens == "Top");
    using tile_cell::make;
    CHECK(ground.cells[3 * 6 + 0] == make(0) && ground.cells[3 * 6 + 5] == make(0));
    CHECK(ground.cells[2 * 6 + 0] == make(2));
    CHECK(ground.cells[2 * 6 + 5] == make(2, true));
    CHECK(ground.cells[1 * 6 + 5] == make(2, false, true));
    CHECK(ground.cells[0] == 0);
    CHECK(deco.cells[2 * 6 + 2] == make(4));

    // The scene: a Node2D, two TileMapLayers naming the layers, the object layer.
    CHECK(m.sceneJson.find("\"layer\": \"Front\"") != std::string::npos);
    const std::string coinScene = R"({ "nodes": [ { "name": "coin", "type": "MapCoin" } ] })";
    // (Loaded without its TileMapLayers: the layers' data isn't compiled into the tests.)
    nlohmann::json withoutTiles = nlohmann::json::parse(m.sceneJson);
    auto &list = withoutTiles["nodes"];
    list.erase(std::remove_if(list.begin(), list.end(),
                              [](const nlohmann::json &n) { return n.value("type", "") == "TileMapLayer"; }),
               list.end());
    CHECK(convertScene(m.sceneJson, {"coin"}, {}, {}, {}, {"level/ground", "level/deco"},
                       [&](const std::string &) { return std::optional<std::string>(
                           R"({ "nodes": [ { "name": "coin", "type": "MapCoin" } ] })"); }).ok());
    ConvertResult r = convertScene(withoutTiles.dump(), {"coin"}, {}, {}, {}, {"level/ground", "level/deco"},
                                   [&](const std::string &name) -> std::optional<std::string> {
                                       return name == "coin" ? std::optional<std::string>(coinScene) : std::nullopt;
                                   });
    for (const std::string &e : r.errors)
        test::fail(__FILE__, __LINE__, "unexpected: " + e);
    CHECK(r.ok());
    SceneData data{"level", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    Node *level = tree.root();
    Node2D *things = level->getNode<Node2D>("things");
    CHECK(things && things->zIndex == 3); // the layer's zIndex property
    // A point without a class: a Marker2D at the point.
    Node2D *spawn = level->getNode<Node2D>("things/spawn");
    CHECK(spawn && spawn->type().name == std::string("Marker2D") && spawn->position == (Vector2{8, 40}));
    // A class naming a node type: that node, at its box's middle.
    Node2D *box = level->getNode<Node2D>("things/box");
    CHECK(box && box->position == (Vector2{32, 24}));
    // A class naming a scene: an instance. A tile object's (x, y) is its bottom-left
    // corner; its properties: int, colour (#aarrggbb), object (a path to its node).
    MapCoin *coin = level->getNode<MapCoin>("things/Coin_3");
    CHECK(coin && coin->position == (Vector2{72, 40}) && coin->value == 5);
    CHECK(coin->tint == Color(rgb15(2, 4, 6)) && coin->target.get() == spawn);
    MapCoin *plain = level->getNode<MapCoin>("things/Coin_4");
    CHECK(plain && plain->value == 1 && plain->position == (Vector2{80, 8}));

    // Another map with the same external tile set shares it.
    ConvertedMap again;
    CHECK(convertMapFile(ROOT, ROOT + "/level.tmj", again, sets, errors, warnings) && sets.size() == 1);

    const std::string cpp = mapsToCpp(sets, {m});
    CHECK(cpp.find("static TileSet dlTileSet0(\"tiles\", dlArt0, 16, 4, 12, TileSetTables{.animations = "
                   "dlTileAnimations0, .animationCount = 1, .customData = dlTileData0, .customDataCount = 3, "
                   ".shapes = dlTileShapes0, .firstShape = dlTileFirstShape0});") != std::string::npos);
    CHECK(cpp.find("{3, false, false, false, 0, {{0, 256}, {256, 0}, {256, 256}, }}") != std::string::npos); // the slope
    CHECK(cpp.find("{6, 2, 48, dlTileFrames0_0}") != std::string::npos);
    CHECK(cpp.find("{\"kind\", core::hashName(\"kind\"), CustomDataType::String, nullptr, dlTileStrings0_0}") !=
          std::string::npos);

    // Without the images: the same scene, the tile sets unbaked.
    std::vector<MapTileSet> bare;
    ConvertedMap quick;
    CHECK(convertMapFile(ROOT, ROOT + "/level.tmj", quick, bare, errors, warnings, /*withImages=*/false));
    CHECK(quick.sceneJson == m.sceneJson && bare.size() == 1 && bare[0].image.width == 0);
    const auto scenes = mapScenes(ROOT);
    CHECK(scenes.size() == 1 && scenes[0].first == "level" && scenes[0].second == m.sceneJson);
    CHECK(cpp.find("static TileMapData dlMap1(\"level/deco\", dlTileSet0, 6, 4, dlMapCells1);") != std::string::npos);
}

TEST(map_errors_for_what_the_ds_cant_show)
{
    std::vector<MapTileSet> sets;
    std::vector<std::string> errors, warnings;
    ConvertedMap m;
    const std::string layer = R"({ "type": "tilelayer", "name": "L", "width": 2, "height": 1, "data": [ 1, 2 ] })";

    CHECK(!convertMapFile("build/tests/maps", writeMap("infinite", mapJson(layer, R"("infinite": true,)")), m, sets,
                          errors, warnings));
    CHECK(hasError(errors, "an infinite map"));

    errors.clear();
    CHECK(!convertMapFile("build/tests/maps", writeMap("rotated", mapJson(
        R"({ "type": "tilelayer", "name": "L", "width": 2, "height": 1, "data": [ 1, 536870914 ] })")), m, sets,
                          errors, warnings)); // 0x20000002: tile 2, rotated
    CHECK(hasError(errors, "1 rotated tiles"));

    errors.clear();
    CHECK(!convertMapFile("build/tests/maps", writeMap("three", mapJson(layer + "," + layer + "," + layer)), m, sets,
                          errors, warnings));
    CHECK(hasError(errors, "3 tile layers"));

    errors.clear();
    CHECK(!convertMapFile("build/tests/maps", writeMap("base64", mapJson(
        R"({ "type": "tilelayer", "name": "L", "width": 2, "height": 1, "encoding": "base64", "data": "AAAA" })")), m,
                          sets, errors, warnings));
    CHECK(hasError(errors, "save tile layer data as CSV"));

    errors.clear();
    CHECK(!convertMapFile("build/tests/maps", writeMap("my-level", mapJson(layer)), m, sets, errors, warnings));
    CHECK(hasError(errors, "letters, digits and _"));
}

// F8b: a layer wider than 64 cells goes to the chunk file, chunk by chunk, padded; an import
// setting keeps it compiled in, and a bad one is an error.
TEST(map_streams_large_layers_in_chunks)
{
    std::string data;
    for (int k = 0; k < 70 * 2; k++)
        data += std::string(k ? ", " : "") + std::to_string(k % 3); // 0 (empty), tile 0, tile 1
    const std::string wide = R"({ "width": 70, "height": 2, "tilewidth": 16, "tileheight": 16, "orientation": "orthogonal",
        "tilesets": [ { "firstgid": 1, "source": "tiles.tsj" } ],
        "layers": [ { "type": "tilelayer", "name": "Ground", "width": 70, "height": 2, "data": [ )" + data + " ] } ] }";
    const std::string path = writeMap("wide", wide);
    std::filesystem::remove("build/tests/maps/wide.import.json");
    std::vector<MapTileSet> sets;
    std::vector<std::string> errors, warnings;
    ConvertedMap m;
    CHECK(convertMapFile("build/tests/maps", path, m, sets, errors, warnings) && m.stream == -1);

    // Three chunks across, one down; cell (x, y) at chunk x / 32, place (y * 32 + x % 32).
    const std::vector<uint16_t> chunks = layerChunks(m.layers[0]);
    CHECK(chunks.size() == size_t(3 * map_chunks::CELLS));
    CHECK(chunks[size_t(1 * 32 + 5)] == m.layers[0].cells[size_t(70 + 5)]);
    CHECK(chunks[size_t(2 * map_chunks::CELLS + 1 * 32 + 69 % 32)] == m.layers[0].cells[size_t(70 + 69)]);
    CHECK(chunks[size_t(2 * map_chunks::CELLS + 6)] == 0 && chunks.back() == 0); // padding

    std::vector<uint8_t> file;
    const std::string cpp = mapsToCpp(sets, {m}, &file);
    CHECK(file.size() == size_t(3 * map_chunks::BYTES));
    CHECK(file[2 * 1] == uint8_t(m.layers[0].cells[1] & 0xFF)); // little-endian
    CHECK(cpp.find("static uint8_t dlMapSlots0[3] = {};") != std::string::npos);
    CHECK(cpp.find("static TileMapData dlMap0(\"wide/Ground\", dlTileSet0, 70, 2, 0u, dlMapSlots0);") !=
          std::string::npos);
    CHECK(cpp.find("MapChunkMemory") != std::string::npos);
    CHECK(mapsToCpp(sets, {m}).find("dlMapCells0") != std::string::npos); // no chunk file: compiled in
    CHECK(mapsToCpp(sets, {m}).find("MapChunkMemory") == std::string::npos); // and no memory for chunks

    std::ofstream("build/tests/maps/wide.import.json") << R"({ "stream": false })";
    ConvertedMap kept;
    CHECK(convertMapFile("build/tests/maps", path, kept, sets, errors, warnings) && kept.stream == 0);
    file.clear();
    CHECK(mapsToCpp(sets, {kept}, &file).find("dlMapCells0") != std::string::npos && file.empty());

    std::ofstream("build/tests/maps/wide.import.json") << R"({ "streamed": true })";
    ConvertedMap bad;
    CHECK(!convertMapFile("build/tests/maps", path, bad, sets, errors, warnings));
    CHECK(hasError(errors, "'streamed' isn't a map import setting"));
    std::filesystem::remove("build/tests/maps/wide.import.json");
}

TEST(map_layer_property_makes_its_cells_changeable)
{
    const std::string cells = R"("type": "tilelayer", "width": 2, "height": 1, "data": [1, 0])";
    const std::string path = writeMap("changeable", mapJson(
        R"({ "name": "walls", )" + cells + R"(, "properties": [
             { "name": "changeableCells", "type": "bool", "value": true } ] }, { "name": "sky", )" + cells + " }"));
    std::vector<MapTileSet> sets;
    std::vector<std::string> errors, warnings;
    ConvertedMap m;
    CHECK(convertMapFile("build/tests/maps", path, m, sets, errors, warnings, false) && errors.empty());
    const nlohmann::json nodes = nlohmann::json::parse(m.sceneJson)["nodes"];
    CHECK(nodes[1]["props"].value("changeableCells", false));
    CHECK(!nodes[2]["props"].contains("changeableCells"));
}
