#include "duality/tools/map_converter.h"

#include "duality/render/tile_map.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

bool readJson(const std::string &path, json &out, std::vector<std::string> &errors)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        errors.push_back(path + ": error: can't read the file");
        return false;
    }
    try
    {
        out = json::parse(in);
    }
    catch (const json::exception &e)
    {
        errors.push_back(path + ": error: not JSON: " + e.what());
        return false;
    }
    return true;
}

std::string slashes(std::string s)
{
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

int getInt(const json &j, const char *key, int fallback = 0)
{
    return j.contains(key) && j[key].is_number_integer() ? j[key].get<int>() : fallback;
}

// A Tiled custom property ("properties": [{ "name", "type", "value" }]).
const json *property(const json &j, const char *name)
{
    if (!j.contains("properties") || !j["properties"].is_array())
        return nullptr;
    for (const json &p : j["properties"])
        if (p.value("name", "") == name && p.contains("value"))
            return &p["value"];
    return nullptr;
}

// Read and bake a tile set (embedded: `j` is it; external: `j` is { firstgid, source }).
// Returns its index in `tileSets`, or -1.
int loadTileSet(const std::string &root, const std::string &mapPath, const std::string &map, const json &j,
                std::vector<MapTileSet> &tileSets, std::vector<std::string> &errors,
                std::vector<std::string> &warnings)
{
    const size_t errorsBefore = errors.size();
    json ts = j;
    std::string where = mapPath, folder = fs::path(mapPath).parent_path().string(), name;
    if (j.contains("source"))
    {
        const std::string file = slashes((fs::path(folder) / j["source"].get<std::string>()).lexically_normal().string());
        for (size_t i = 0; i < tileSets.size(); i++)
            if (tileSets[i].source == file)
                return int(i); // converted for another map already
        if (fs::path(file).extension() != ".tsj" && fs::path(file).extension() != ".json")
        {
            errors.push_back(mapPath + ": error: tile set '" + file + "' isn't JSON: save it from Tiled as .tsj");
            return -1;
        }
        if (!readJson(file, ts, errors))
            return -1;
        where = file;
        folder = fs::path(file).parent_path().string();
        name = slashes(fs::path(file).lexically_relative(root).replace_extension().string());
    }
    else
        name = map + "/" + ts.value("name", "tiles");

    MapTileSet out;
    out.name = name;
    out.source = j.contains("source") ? where : mapPath + "#" + name;
    const int tw = getInt(ts, "tilewidth"), th = getInt(ts, "tileheight");
    out.tileSize = tw;
    out.columns = getInt(ts, "columns");
    out.tileCount = getInt(ts, "tilecount");
    if (tw != th || (tw != 8 && tw != 16 && tw != 32))
        errors.push_back(where + ": error: tile set '" + name + "': tiles are " + std::to_string(tw) + "x" +
                         std::to_string(th) + "; they must be square, 8, 16 or 32 pixels");
    if (getInt(ts, "margin") || getInt(ts, "spacing"))
        errors.push_back(where + ": error: tile set '" + name + "': margin and spacing must be 0");
    if (!ts.contains("image") || !ts["image"].is_string())
    {
        errors.push_back(where + ": error: tile set '" + name + "' has no single image (image collections aren't "
                                 "supported)");
        return -1;
    }
    if (errors.size() > errorsBefore)
        return -1;

    const std::string imagePath = slashes((fs::path(folder) / ts["image"].get<std::string>()).lexically_normal().string());
    ArtImage image;
    const std::string ext = fs::path(imagePath).extension().string();
    const bool read = ext == ".png" ? readPng(imagePath, image, errors) : readAseprite(imagePath, image, errors);
    if (!read)
        return -1;
    if (!bakeArt(image, name + "/image", imagePath, out.image, errors, warnings, /*asBackground=*/true))
        return -1;
    tileSets.push_back(std::move(out));
    return int(tileSets.size() - 1);
}

bool isIdentifier(const std::string &s)
{
    if (s.empty() || std::isdigit(static_cast<unsigned char>(s[0])))
        return false;
    for (char c : s)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_')
            return false;
    return true;
}

} // namespace

std::vector<std::string> findMapFiles(const std::string &root)
{
    std::vector<std::string> files;
    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec))
        return files;
    for (const auto &e : fs::recursive_directory_iterator(root, ec))
        if (e.is_regular_file() && e.path().extension() == ".tmj")
            files.push_back(slashes(e.path().string()));
    std::sort(files.begin(), files.end());
    return files;
}

std::string mapName(const std::string &root, const std::string &path)
{
    return slashes(fs::path(path).lexically_relative(root).replace_extension().string());
}

bool convertMapFile(const std::string &root, const std::string &path, ConvertedMap &out,
                    std::vector<MapTileSet> &tileSets, std::vector<std::string> &errors,
                    std::vector<std::string> &warnings)
{
    const size_t errorsBefore = errors.size();
    out.path = path;
    out.name = mapName(root, path);
    if (!isIdentifier(out.name))
    {
        errors.push_back(path + ": error: a map is a scene, so its name must be letters, digits and _, and it must "
                                "be directly in the maps folder (tile sets may be in subfolders)");
        return false;
    }
    json map;
    if (!readJson(path, map, errors))
        return false;
    if (map.value("infinite", false))
    {
        errors.push_back(path + ": error: an infinite map; untick Map > Map Properties > Infinite in Tiled");
        return false;
    }
    if (map.value("orientation", "orthogonal") != "orthogonal")
    {
        errors.push_back(path + ": error: only orthogonal maps are supported");
        return false;
    }
    const int tileW = getInt(map, "tilewidth"), tileH = getInt(map, "tileheight");

    // The tile sets, each with the first global tile ID it covers.
    struct Range
    {
        int first, tileSet;
    };
    std::vector<Range> ranges;
    if (map.contains("tilesets"))
        for (const json &t : map["tilesets"])
        {
            const int index = loadTileSet(root, path, out.name, t, tileSets, errors, warnings);
            if (index >= 0)
                ranges.push_back({getInt(t, "firstgid", 1), index});
        }
    std::sort(ranges.begin(), ranges.end(), [](const Range &a, const Range &b) { return a.first < b.first; });
    if (errors.size() > errorsBefore)
        return false;

    // Tile layers, bottom to top (groups are looked into; object layers come in 13c part 3).
    std::vector<const json *> layers;
    std::vector<const json *> stack;
    if (map.contains("layers"))
        for (auto it = map["layers"].rbegin(); it != map["layers"].rend(); ++it)
            stack.push_back(&*it);
    while (!stack.empty())
    {
        const json *l = stack.back();
        stack.pop_back();
        const std::string type = l->value("type", "");
        if (type == "group" && l->contains("layers"))
            for (auto it = (*l)["layers"].rbegin(); it != (*l)["layers"].rend(); ++it)
                stack.push_back(&*it);
        else if (type == "tilelayer")
            layers.push_back(l);
    }
    if (layers.size() > 2)
        errors.push_back(path + ": error: " + std::to_string(layers.size()) + " tile layers; a screen shows two (the "
                                "Back and Front image layers): merge some");

    for (size_t li = 0; li < layers.size() && li < 2; li++)
    {
        const json &l = *layers[li];
        MapLayer layer;
        const std::string layerName = l.value("name", "layer" + std::to_string(li));
        layer.name = out.name + "/" + layerName;
        layer.node = layerName;
        std::replace(layer.node.begin(), layer.node.end(), '/', '_');
        layer.front = li == 1;
        layer.width = getInt(l, "width");
        layer.height = getInt(l, "height");
        if (const json *z = property(l, "zIndex"); z && z->is_number_integer())
            layer.zIndex = z->get<int>();
        if (const json *s = property(l, "screens"); s && s->is_string())
            layer.screens = s->get<std::string>();
        if (l.value("encoding", "csv") != "csv" || !l.contains("data") || !l["data"].is_array())
        {
            errors.push_back(path + ": error: layer '" + layerName + "': save tile layer data as CSV (Map > Map "
                                    "Properties > Tile Layer Format)");
            continue;
        }
        const json &data = l["data"];
        if (int(data.size()) != layer.width * layer.height)
        {
            errors.push_back(path + ": error: layer '" + layerName + "': its data isn't width x height");
            continue;
        }
        layer.cells.resize(data.size());
        int rotated = 0, mixed = 0;
        for (size_t i = 0; i < data.size(); i++)
        {
            const uint32_t v = data[i].get<uint32_t>();
            const uint32_t gid = v & 0x0FFFFFFFu;
            if (!gid)
                continue;
            if (v & 0x20000000u)
            {
                rotated++;
                continue;
            }
            int set = -1, local = 0;
            for (const Range &r : ranges)
                if (int(gid) >= r.first)
                {
                    set = r.tileSet;
                    local = int(gid) - r.first;
                }
            if (set < 0)
                continue;
            if (layer.tileSet < 0)
                layer.tileSet = set;
            if (set != layer.tileSet)
            {
                mixed++;
                continue;
            }
            layer.cells[i] = tile_cell::make(local, v & 0x80000000u, v & 0x40000000u);
        }
        if (rotated)
            errors.push_back(path + ": error: layer '" + layerName + "': " + std::to_string(rotated) +
                             " rotated tiles; the DS can flip a tile but not rotate it (use flips only)");
        if (mixed)
            errors.push_back(path + ": error: layer '" + layerName + "': tiles from more than one tile set; a "
                                    "layer uses one");
        if (layer.tileSet < 0)
        {
            warnings.push_back(path + ": warning: layer '" + layerName + "' is empty; left out");
            continue;
        }
        const MapTileSet &set = tileSets[size_t(layer.tileSet)];
        if (set.tileSize != tileW || set.tileSize != tileH)
            errors.push_back(path + ": error: layer '" + layerName + "': tile set '" + set.name + "' has " +
                             std::to_string(set.tileSize) + " px tiles, the map " + std::to_string(tileW) + "x" +
                             std::to_string(tileH));
        out.layers.push_back(std::move(layer));
    }
    if (errors.size() > errorsBefore)
        return false;

    // The scene: a Node2D and the layers.
    json nodes = json::array();
    nodes.push_back({{"name", out.name}, {"type", "Node2D"}});
    for (const MapLayer &layer : out.layers)
        nodes.push_back({{"name", layer.node},
                         {"type", "TileMapLayer"},
                         {"parent", "."},
                         {"props",
                          {{"map", layer.name},
                           {"layer", layer.front ? "Front" : "Back"},
                           {"screens", layer.screens},
                           {"zIndex", layer.zIndex}}}});
    out.sceneJson = json{{"nodes", nodes}}.dump(2);
    return true;
}

std::vector<std::string> mapLayerNames(const std::string &root, std::vector<std::string> &errors)
{
    // The names need the layers, not the images: read just enough.
    std::vector<std::string> names;
    for (const std::string &file : findMapFiles(root))
    {
        json map;
        if (!readJson(file, map, errors) || !map.contains("layers"))
            continue;
        std::vector<const json *> stack;
        for (auto it = map["layers"].rbegin(); it != map["layers"].rend(); ++it)
            stack.push_back(&*it);
        while (!stack.empty())
        {
            const json *l = stack.back();
            stack.pop_back();
            if (l->value("type", "") == "group" && l->contains("layers"))
                for (auto it = (*l)["layers"].rbegin(); it != (*l)["layers"].rend(); ++it)
                    stack.push_back(&*it);
            else if (l->value("type", "") == "tilelayer")
                names.push_back(mapName(root, file) + "/" + l->value("name", ""));
        }
    }
    return names;
}

std::string mapsToCpp(const std::vector<MapTileSet> &tileSets, const std::vector<ConvertedMap> &maps)
{
    std::vector<BakedArt> images;
    for (const MapTileSet &t : tileSets)
        images.push_back(t.image);
    std::ostringstream o;
    o << artToCpp(images); // dlArt0.. are the tile sets' images, in order
    o << "\n// Tile sets and map layers (docs/tilemaps.html), from the maps folder.\n"
         "#include \"duality/render/tile_map.h\"\n";
    for (size_t i = 0; i < tileSets.size(); i++)
        o << "static TileSet dlTileSet" << i << "(\"" << tileSets[i].name << "\", dlArt" << i << ", "
          << tileSets[i].tileSize << ", " << tileSets[i].columns << ", " << tileSets[i].tileCount << ");\n";
    int n = 0;
    for (const ConvertedMap &m : maps)
        for (const MapLayer &l : m.layers)
        {
            o << "\n// " << l.name << ": " << l.width << "x" << l.height << " tiles\n";
            o << "static const uint16_t dlMapCells" << n << "[] = {";
            for (size_t k = 0; k < l.cells.size(); k++)
                o << (k % 16 == 0 ? "\n    " : " ") << l.cells[k] << ",";
            o << "\n};\n";
            o << "static TileMapData dlMap" << n << "(\"" << l.name << "\", dlTileSet" << l.tileSet << ", " << l.width
              << ", " << l.height << ", dlMapCells" << n << ");\n";
            n++;
        }
    return o.str();
}
