// RuntimeMaps: a game's Tiled maps converted while the program runs, instead of
// compiled into it from a generated maps.cpp. PC only. The editor shows a game's
// tile layers this way without building it (docs/editor-plan.md, section 7.2), like
// RuntimeTexture (runtime_texture.h) and RuntimeFont (runtime_font.h).
//
// For every map under the folder (map_converter.h) it makes what maps.cpp would
// define: each tile set's image (a RuntimeTexture), its TileSet (with its tile
// animations and collision shapes; custom data is left out, as only game code reads
// it), and a TileMapData per tile layer. They join the lists that TileSet::find and
// TileMapData::find search, for as long as this object lives. It also keeps each
// map's scene (its JSON), for scenes that place a map as an instance.
//
// Destroy it only when no node uses its maps or images (unload the scene first).

#pragma once

#include "duality/asset_pipeline/art/runtime_texture.h"
#include "duality/asset_pipeline/maps/map_converter.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

class RuntimeMaps
{
public:
    RuntimeMaps() = default;
    RuntimeMaps(const RuntimeMaps &) = delete;
    RuntimeMaps &operator=(const RuntimeMaps &) = delete;
    ~RuntimeMaps();

    // What convertMapFile made from a folder's maps, before anything is registered (the editor
    // converts on a worker thread and registers on its own).
    struct Converted
    {
        std::vector<MapTileSet> tileSets;
        std::vector<ConvertedMap> maps;
    };
    // Every .tmj under `root`. Maps with errors are skipped, their messages added to
    // `errors`. Call once.
    void load(const std::string &root, std::vector<std::string> &errors, std::vector<std::string> &warnings);
    // Registers maps converted earlier, as load() does. Call once.
    void adopt(Converted converted);

    // (scene name, scene JSON) of every map that converted.
    const std::vector<std::pair<std::string, std::string>> &scenes() const { return scenes_; }
    // The tile layers' data names ("level1/Ground").
    std::vector<std::string> layerNames() const;

private:
    // One tile set: what its TileSet points into, then the TileSet.
    struct RuntimeTileSet
    {
        std::string name;
        std::unique_ptr<RuntimeTexture> image;
        std::vector<std::vector<TileAnimationFrame>> frames;
        std::vector<TileAnimation> animations;
        std::vector<TileCollisionShape> shapes;
        std::vector<uint16_t> firstShape;
        std::unique_ptr<TileSet> tileSet; // last: destroyed first
    };

    std::vector<std::unique_ptr<RuntimeTileSet>> tileSets_;
    std::vector<std::unique_ptr<MapLayer>> layers_; // the cells and names the TileMapData point into
    std::vector<std::unique_ptr<TileMapData>> maps_; // destroyed before the tile sets (~RuntimeMaps)
    std::vector<std::pair<std::string, std::string>> scenes_;
};
