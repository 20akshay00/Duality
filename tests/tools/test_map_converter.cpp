// Tests for the map converter (13c): Tiled's JSON maps and tile sets
// (tests/data/maps, written by a script as Tiled writes them) into tile sets,
// layer data and a scene; and the errors for what the DS can't show.

#include "duality/render/tile_map.h"
#include "duality/tools/map_converter.h"
#include "duality/tools/scene_converter.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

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
          sets[0].tileCount == 8);
    CHECK(sets[0].image.background && sets[0].image.width == 64 && sets[0].image.height == 32);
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

    // The scene: a Node2D and two TileMapLayers naming the layers.
    ConvertResult r = convertScene(m.sceneJson, {}, {}, {}, {}, {"level/ground", "level/deco"});
    CHECK(r.ok());
    CHECK(m.sceneJson.find("\"layer\": \"Front\"") != std::string::npos);

    // Another map with the same external tile set shares it.
    ConvertedMap again;
    CHECK(convertMapFile(ROOT, ROOT + "/level.tmj", again, sets, errors, warnings) && sets.size() == 1);

    const std::string cpp = mapsToCpp(sets, {m});
    CHECK(cpp.find("static TileSet dlTileSet0(\"tiles\", dlArt0, 16, 4, 8);") != std::string::npos);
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
