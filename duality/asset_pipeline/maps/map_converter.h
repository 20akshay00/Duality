// The map converter: Tiled maps -> scenes, tile sets and map data compiled into the
// game. PC only. Design: docs/learning/tilemaps.html, section 4. Run by dlscene.
//
// A game's maps live under one folder (MAPDIR, default maps/), searched
// recursively, saved from Tiled as JSON (.tmj). A map's name is its path there
// without the extension, and it becomes a scene of that name:
//
//     maps/level1.tmj   ->   scene "level1": a Node2D, and a TileMapLayer per tile
//                            layer, named after the layer; its data "level1/LAYER"
//
// Tile sets are embedded in the map or external (.tsj, JSON), each with one image
// (PNG or Aseprite) of square tiles of 8, 16 or 32 pixels, no margin or spacing.
// The image becomes a background texture (8x8 hardware tiles, deduplicated with
// flips; texture.h), named after the tile set: an external one by its path under
// the maps folder without the extension ("tiles/forest"), an embedded one as
// "MAP/TILESETNAME". An external tile set used by several maps is converted once.
//
// Layers: tile layers, bottom to top: the first is the Back image layer (BG3), the
// second the Front one (BG2); more than two is an error (docs/learning/tilemaps.html,
// section 1). Each layer uses tiles of one tile set. Flipped tiles keep their
// flips; rotated ones (Tiled's diagonal flip) are an error: the hardware can't
// rotate a tile. Layer properties (Tiled's custom properties): "zIndex" (int),
// "screens" ("Top", "Bottom" or "Both", the default), "changeableCells" (bool). Fixed-size maps only (not
// Tiled's "infinite" ones), with layer data as CSV (Tiled's default for JSON).
//
// Tile sets: tile animations (frame durations rounded to 1/60 s) and tile
// properties (custom data layers, one per property name: int, bool, float, string;
// render/2d/tile_set.h) are kept. So are tile collision shapes (13d; Tiled's tile
// collision editor): rectangles, convex polygons of up to 8 points, and circles
// (ellipses as wide as high); unrotated. A shape is one-way when it has a bool
// property "oneWay", or its tile has one (a platform to jump through). In the same way
// "area" makes a shape that blocks nothing and that Area2Ds detect (spikes, water).
//
// Object layers (13c part 3) become a Node2D each, named after the layer, with a node
// per object: an object whose class (Tiled's "Class", "type" in the file) names a
// scene is an instance of it, one naming a node type is a node of that type, one
// without a class a Marker2D (a point for the game to find by name). An object without
// a name is named after its class, capitalised, and its id ("Coin_7"). Its position:
// a point's, else the middle of its box (tile objects included). Its custom
// properties become the node's properties (int, float, bool, string, file, colour;
// an object property becomes a NodeRef path to that object's node).
//
// Large layers (F8b): a layer wider or taller than STREAM_CELLS cells stays in the ROM's files
// (map_chunks::FILE, render/2d/map_chunk_cache.h) in chunks of 32x32 cells, read as the camera
// nears them; smaller ones are compiled in. maps/NAME.import.json overrides it for a map's layers:
//
//     maps/overworld.import.json    { "stream": false }    // every layer compiled in
//
// An unknown key is an error.

#pragma once

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/render/2d/tile_map_data.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct MapTileAnimation
{
    int tile = 0;
    std::vector<TileAnimationFrame> frames; // durations in ticks of 1/60 s
};

struct MapCustomDataLayer // a custom data layer: one value per tile
{
    std::string name;
    CustomDataType type = CustomDataType::Int;
    std::vector<int32_t> values;      // tileCount entries (Int, Bool, Fx12 raw)
    std::vector<std::string> strings; // tileCount entries (String)
};

struct MapTileCollisionShape
{
    std::vector<std::array<int, 2>> points; // (x, y) in 1/16 px from the tile's corner, positive sense
    int radius = 0;                         // 1/16 px
    bool oneWay = false, box = false, area = false;
};

struct MapTileSet
{
    std::string name;  // the TileSet's name; its image texture is "NAME/image"
    std::string source; // where it was read from (for messages and to share it)
    BakedArt image;     // empty when read without images
    int tileSize = 0, columns = 0, tileCount = 0;
    std::vector<MapTileAnimation> animations;
    std::vector<MapCustomDataLayer> customData;
    std::vector<MapTileCollisionShape> collision; // every tile's, tile by tile
    std::vector<int> firstShape;                  // tileCount + 1 (empty without shapes)
};

struct MapLayer
{
    std::string name; // "MAP/LAYER": the TileMapData's name
    std::string node; // the TileMapLayer node's name
    int tileSet = -1; // index into the tile sets
    int width = 0, height = 0;
    std::vector<uint16_t> cells; // tile_cell values (render/2d/tile_map_data.h)
    bool front = false;          // the Front image layer (else Back)
    int zIndex = 0;
    std::string screens = "Both";
    bool changeableCells = false; // TileMapLayer::changeableCells
};

struct ConvertedMap
{
    std::string name; // the scene's name
    std::string path;
    int stream = -1; // maps/NAME.import.json's "stream": -1 by size, 0 compiled in, 1 streamed
    std::vector<MapLayer> layers;
    std::string sceneJson; // the scene, as a scene file would say it (scene_converter.h)
};

constexpr int STREAM_CELLS = 64; // layers wider or taller than this are streamed by default

// Whether a layer of `width` x `height` cells is streamed, given its map's "stream" setting.
inline bool isLayerStreamed(int width, int height, int stream)
{
    return stream >= 0 ? stream == 1 : width > STREAM_CELLS || height > STREAM_CELLS;
}

// A streamed layer's cells as the chunk file holds them: chunk by chunk, row of chunks by row,
// each 32x32 cells row by row, padded with empty cells past the map's edges.
std::vector<uint16_t> layerChunks(const MapLayer &layer);

// A map's import settings (maps/NAME.import.json beside `mapPath`): `stream` -1 without the file
// or the key. False, with errors as "path: error: ...", if the file isn't valid.
bool readMapImportSettings(const std::string &mapPath, int &stream, std::vector<std::string> &errors);

// Every .tmj file under `root`, recursively, sorted (with '/' separators).
std::vector<std::string> findMapFiles(const std::string &root);
// A map's name: its path under `root` without the extension.
std::string mapName(const std::string &root, const std::string &path);

// Read one map. Its tile sets are added to `tileSets` (an external one only once).
// Problems go to `errors` as "path: error: ...". `withImages` false skips reading
// and baking the tile sets' images (enough for the map's scene).
bool convertMapFile(const std::string &root, const std::string &path, ConvertedMap &out,
                    std::vector<MapTileSet> &tileSets, std::vector<std::string> &errors,
                    std::vector<std::string> &warnings, bool withImages = true);

// The scene of every map under `root` by name (its JSON), without the images; for
// scenes that instance maps, and the scene run. Problems are left out (the map run
// reports them): a map that doesn't convert is missing.
std::vector<std::pair<std::string, std::string>> mapScenes(const std::string &root);

// The layer data names ("level1/Ground") of maps, without converting the tile sets
// (for checking scenes that name them).
std::vector<std::string> mapLayerNames(const std::string &root, std::vector<std::string> &errors);

// C++ source defining the tile set images, the TileSets and the TileMapData (the
// generated maps.cpp). With `chunkFile`, streamed layers' chunks are appended to it and their
// data names their offset; without, every layer is compiled in.
std::string mapsToCpp(const std::vector<MapTileSet> &tileSets, const std::vector<ConvertedMap> &maps,
                      std::vector<uint8_t> *chunkFile = nullptr);

// The map run: every map under `root` into the generated maps.cpp (its tile sets' images, TileSets
// and TileMapData). With `streamOut` (the ROM's files folder), streamed layers go to
// streamOut/maps/chunks.bin, rewritten only when it changes and removed when none is streamed;
// without, every layer is compiled in. The maps' scenes are not in it: the scene run compiles them with the scene files,
// whose objects may be instances of them.
GeneratedCpp makeMapsCpp(const std::string &root, const std::string &streamOut = "");
