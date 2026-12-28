#include "duality/asset_pipeline/maps/map_converter.h"
#include "duality/asset_pipeline/project/utf8_path.h"

#include "duality/render/2d/map_chunk_cache.h"
#include "duality/render/2d/tile_map_data.h"

#include "third_party/nlohmann/json.hpp"

#include "duality/core/math/geometry/point_cast.h"
#include "duality/nodes/object/registry.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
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
                std::vector<std::string> &warnings, bool withImages)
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

    // Animations and custom data (Tiled: "tiles": [{ "id", "animation", "properties" }]).
    if (ts.contains("tiles") && ts["tiles"].is_array())
    {
        for (const json &t : ts["tiles"])
        {
            const int id = getInt(t, "id", -1);
            if (id < 0 || id >= out.tileCount)
                continue;
            if (t.contains("animation") && t["animation"].is_array() && !t["animation"].empty())
            {
                MapTileAnimation a;
                a.tile = id;
                for (const json &f : t["animation"])
                {
                    const int tile = getInt(f, "tileid", -1), ms = getInt(f, "duration", 100);
                    if (tile < 0 || tile >= out.tileCount)
                    {
                        errors.push_back(where + ": error: tile set '" + name + "': tile " + std::to_string(id) +
                                         "'s animation shows tile " + std::to_string(tile) + ", which isn't in it");
                        continue;
                    }
                    a.frames.push_back({uint16_t(tile), uint16_t(std::clamp((ms * 60 + 500) / 1000, 1, 65535))});
                }
                out.animations.push_back(std::move(a));
            }
            if (t.contains("properties") && t["properties"].is_array())
                for (const json &p : t["properties"])
                {
                    const std::string pname = p.value("name", ""), ptype = p.value("type", "string");
                    CustomDataType type;
                    if (ptype == "int")
                        type = CustomDataType::Int;
                    else if (ptype == "bool")
                        type = CustomDataType::Bool;
                    else if (ptype == "float")
                        type = CustomDataType::Fx12;
                    else if (ptype == "string" || ptype == "file" || ptype == "color")
                        type = CustomDataType::String;
                    else
                    {
                        errors.push_back(where + ": error: tile set '" + name + "': tile property '" + pname +
                                         "' is a " + ptype + "; tiles may have int, bool, float and string ones");
                        continue;
                    }
                    MapCustomDataLayer *layer = nullptr;
                    for (MapCustomDataLayer &d : out.customData)
                        if (d.name == pname)
                            layer = &d;
                    if (!layer)
                    {
                        MapCustomDataLayer d;
                        d.name = pname;
                        d.type = type;
                        d.values.assign(size_t(out.tileCount), 0);
                        d.strings.assign(size_t(out.tileCount), "");
                        out.customData.push_back(std::move(d));
                        layer = &out.customData.back();
                    }
                    if (layer->type != type)
                    {
                        errors.push_back(where + ": error: tile set '" + name + "': tile property '" + pname +
                                         "' has different types on different tiles");
                        continue;
                    }
                    const json &v = p.contains("value") ? p["value"] : json();
                    if (type == CustomDataType::String)
                        layer->strings[size_t(id)] = v.is_string() ? v.get<std::string>() : "";
                    else if (type == CustomDataType::Fx12)
                        layer->values[size_t(id)] = v.is_number() ? int32_t(std::llround(v.get<double>() * 4096)) : 0;
                    else if (type == CustomDataType::Bool)
                        layer->values[size_t(id)] = v.is_boolean() && v.get<bool>() ? 1 : 0;
                    else
                        layer->values[size_t(id)] = v.is_number_integer() ? v.get<int32_t>() : 0;
                }
        }
        std::sort(out.animations.begin(), out.animations.end(),
                  [](const MapTileAnimation &a, const MapTileAnimation &b) { return a.tile < b.tile; });
    }

    // Collision shapes (Tiled: a tile's "objectgroup"), tile by tile.
    std::vector<std::vector<MapTileCollisionShape>> perTile(size_t(out.tileCount));
    if (ts.contains("tiles") && ts["tiles"].is_array())
        for (const json &t : ts["tiles"])
        {
            const int id = getInt(t, "id", -1);
            if (id < 0 || id >= out.tileCount || !t.contains("objectgroup") || !t["objectgroup"].contains("objects"))
                continue;
            // A bool property of a shape, or of its whole tile.
            const auto isMarked = [](const json &object, const char *name) {
                const json *p = property(object, name);
                return p && p->is_boolean() && p->get<bool>();
            };
            for (const json &o : t["objectgroup"]["objects"])
            {
                const std::string at = where + ": error: tile set '" + name + "': tile " + std::to_string(id) +
                                       "'s collision shape " + std::to_string(getInt(o, "id")) + ": ";
                if (o.value("rotation", 0.0) != 0.0)
                {
                    errors.push_back(at + "rotated; draw it unrotated (a polygon can be any slope)");
                    continue;
                }
                if (o.value("point", false))
                    continue; // a marker, not a shape
                if (o.contains("polyline"))
                {
                    errors.push_back(at + "a polyline; use a closed polygon");
                    continue;
                }
                const double x = o.value("x", 0.0), y = o.value("y", 0.0), w = o.value("width", 0.0),
                             h = o.value("height", 0.0);
                auto unit = [](double v) { return int(std::lround(v * TileCollisionShape::UNIT)); };
                MapTileCollisionShape shape;
                shape.oneWay = isMarked(t, "oneWay") || isMarked(o, "oneWay");
                shape.area = isMarked(t, "area") || isMarked(o, "area");
                if (o.value("ellipse", false))
                {
                    if (std::fabs(w - h) > 0.01)
                    {
                        errors.push_back(at + "an ellipse " + std::to_string(w) + " x " + std::to_string(h) +
                                         "; only circles (as wide as high)");
                        continue;
                    }
                    shape.points.push_back({unit(x + w / 2), unit(y + h / 2)});
                    shape.radius = unit(w / 2);
                }
                else
                {
                    std::vector<Vector2> pts;
                    if (o.contains("polygon"))
                        for (const json &p : o["polygon"])
                            pts.push_back({fx12::fromRaw(unit(x + p.value("x", 0.0)) << 8),
                                           fx12::fromRaw(unit(y + p.value("y", 0.0)) << 8)});
                    else
                        pts = {{fx12::fromRaw(unit(x) << 8), fx12::fromRaw(unit(y) << 8)},
                               {fx12::fromRaw(unit(x + w) << 8), fx12::fromRaw(unit(y) << 8)},
                               {fx12::fromRaw(unit(x + w) << 8), fx12::fromRaw(unit(y + h) << 8)},
                               {fx12::fromRaw(unit(x) << 8), fx12::fromRaw(unit(y + h) << 8)}};
                    if (pts.size() > size_t(MAX_POLYGON_POINTS) || pts.size() < 3)
                    {
                        errors.push_back(at + std::to_string(pts.size()) + " points; a shape has 3 to " +
                                         std::to_string(MAX_POLYGON_POINTS));
                        continue;
                    }
                    if (!orientPolygon(pts.data(), int(pts.size())))
                    {
                        errors.push_back(at + "not convex; split it into convex polygons");
                        continue;
                    }
                    for (const Vector2 &p : pts)
                        shape.points.push_back({p.x.raw() >> 8, p.y.raw() >> 8});
                    // An axis-aligned rectangle takes the fast path.
                    const auto &q = shape.points;
                    shape.box = q.size() == 4 && ((q[0][0] == q[1][0] && q[1][1] == q[2][1] && q[2][0] == q[3][0] &&
                                                   q[3][1] == q[0][1]) ||
                                                  (q[0][1] == q[1][1] && q[1][0] == q[2][0] && q[2][1] == q[3][1] &&
                                                   q[3][0] == q[0][0]));
                }
                perTile[size_t(id)].push_back(std::move(shape));
            }
        }
    bool anyShape = false;
    for (const auto &shapes : perTile)
        anyShape = anyShape || !shapes.empty();
    if (anyShape)
        for (size_t k = 0; k <= perTile.size(); k++)
        {
            out.firstShape.push_back(int(out.collision.size()));
            if (k < perTile.size())
                out.collision.insert(out.collision.end(), perTile[k].begin(), perTile[k].end());
        }
    if (errors.size() > errorsBefore)
        return -1;
    if (!withImages)
    {
        tileSets.push_back(std::move(out));
        return int(tileSets.size() - 1);
    }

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

bool readMapImportSettings(const std::string &mapPath, int &stream, std::vector<std::string> &errors)
{
    stream = -1;
    const std::string importPath = mapPath.substr(0, mapPath.size() - 4) + ".import.json";
    if (!std::filesystem::exists(utf8Path(importPath)))
        return true;
    json settings;
    if (!readJson(importPath, settings, errors))
        return false;
    if (!settings.is_object())
    {
        errors.push_back(importPath + ": error: import settings are an object, as { \"stream\": true }");
        return false;
    }
    for (auto it = settings.begin(); it != settings.end(); ++it)
    {
        if (it.key() == "stream" && it.value().is_boolean())
            stream = it.value().get<bool>() ? 1 : 0;
        else
        {
            errors.push_back(importPath + ": error: '" + it.key() +
                             "' isn't a map import setting (\"stream\": true or false is)");
            return false;
        }
    }
    return true;
}

bool convertMapFile(const std::string &root, const std::string &path, ConvertedMap &out,
                    std::vector<MapTileSet> &tileSets, std::vector<std::string> &errors,
                    std::vector<std::string> &warnings, bool withImages)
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
    if (!readMapImportSettings(path, out.stream, errors))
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

    // The tile sets, each with the first global tile ID (Tiled's "firstgid") it covers.
    struct TileSetGidRange
    {
        int firstGid, tileSet;
    };
    std::vector<TileSetGidRange> ranges;
    if (map.contains("tilesets"))
        for (const json &t : map["tilesets"])
        {
            const int index = loadTileSet(root, path, out.name, t, tileSets, errors, warnings, withImages);
            if (index >= 0)
                ranges.push_back({getInt(t, "firstgid", 1), index});
        }
    std::sort(ranges.begin(), ranges.end(),
              [](const TileSetGidRange &a, const TileSetGidRange &b) { return a.firstGid < b.firstGid; });
    if (errors.size() > errorsBefore)
        return false;

    // Tile layers and object layers, bottom to top (groups are looked into).
    std::vector<const json *> layers, objectLayers;
    std::vector<std::pair<bool, size_t>> order; // (is an object layer, index): the scene's order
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
        {
            order.push_back({false, layers.size()});
            layers.push_back(l);
        }
        else if (type == "objectgroup")
        {
            order.push_back({true, objectLayers.size()});
            objectLayers.push_back(l);
        }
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
        if (const json *c = property(l, "changeableCells"); c && c->is_boolean())
            layer.changeableCells = c->get<bool>();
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
            for (const TileSetGidRange &r : ranges)
                if (int(gid) >= r.firstGid)
                {
                    set = r.tileSet;
                    local = int(gid) - r.firstGid;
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
            layer.width = -1; // marks it for the scene below
            out.layers.push_back(std::move(layer));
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

    // The scene: a Node2D, the tile layers and the object layers, in Tiled's order.
    json nodes = json::array();
    nodes.push_back({{"name", out.name}, {"type", "Node2D"}});
    std::vector<std::string> used; // the root's children's names
    auto unique = [&](std::string name) {
        std::replace(name.begin(), name.end(), '/', '_');
        std::string n = name;
        for (int i = 2; std::find(used.begin(), used.end(), n) != used.end(); i++)
            n = name + "_" + std::to_string(i);
        used.push_back(n);
        return n;
    };
    std::vector<std::string> objectLayerNodes;
    // Names first (object properties may point at objects in any layer).
    std::vector<std::string> tileLayerNodes;
    for (const auto &[isObjects, index] : order)
    {
        if (isObjects)
            objectLayerNodes.push_back(unique((*objectLayers[index]).value("name", "objects")));
        else if (index < out.layers.size())
            tileLayerNodes.push_back(out.layers[index].width < 0 ? std::string() : unique(out.layers[index].node));
    }
    std::map<int, std::string> objectPaths; // Tiled object id -> path from the root
    std::vector<std::vector<std::string>> objectNames(objectLayers.size());
    for (size_t li = 0; li < objectLayers.size(); li++)
    {
        const json &l = *objectLayers[li];
        std::vector<std::string> names;
        if (l.contains("objects") && l["objects"].is_array())
            for (const json &o : l["objects"])
            {
                const int id = getInt(o, "id");
                std::string cls = o.value("type", o.value("class", ""));
                std::string base = o.value("name", "");
                if (base.empty()) // named like a Godot node: the class, capitalised ("Coin_7")
                {
                    base = cls.empty() ? std::string("Object") : cls.substr(cls.find_last_of('/') + 1);
                    base[0] = char(std::toupper(static_cast<unsigned char>(base[0])));
                    base += "_" + std::to_string(id);
                }
                std::replace(base.begin(), base.end(), '/', '_');
                std::string n = base;
                if (std::find(names.begin(), names.end(), n) != names.end())
                    n = base + "_" + std::to_string(id);
                names.push_back(n);
                objectPaths[id] = objectLayerNodes[li] + "/" + n;
            }
        objectNames[li] = std::move(names);
    }

    size_t tileLayer = 0;
    for (const auto &[isObjects, index] : order)
    {
        if (!isObjects)
        {
            if (index >= out.layers.size())
                continue;
            const MapLayer &layer = out.layers[index];
            const std::string node = tileLayerNodes[tileLayer++];
            if (layer.width < 0)
                continue; // empty: left out
            nodes.push_back({{"name", node},
                             {"type", "TileMapLayer"},
                             {"parent", "."},
                             {"props",
                              {{"map", layer.name},
                               {"layer", layer.front ? "Front" : "Back"},
                               {"screens", layer.screens},
                               {"zIndex", layer.zIndex}}}});
            if (layer.changeableCells)
                nodes.back()["props"]["changeableCells"] = true;
            continue;
        }
        const json &l = *objectLayers[index];
        const std::string layerNode = objectLayerNodes[index];
        json layerProps = json::object();
        if (const json *z = property(l, "zIndex"); z && z->is_number_integer())
            layerProps["zIndex"] = z->get<int>();
        nodes.push_back({{"name", layerNode}, {"type", "Node2D"}, {"parent", "."}, {"props", layerProps}});
        if (!l.contains("objects") || !l["objects"].is_array())
            continue;
        size_t k = 0;
        for (const json &o : l["objects"])
        {
            const std::string name = objectNames[index][k++];
            const std::string where = path + ": object '" + layerNode + "/" + name + "'";
            const std::string cls = o.value("type", o.value("class", ""));
            const double x = o.value("x", 0.0), y = o.value("y", 0.0), w = o.value("width", 0.0),
                         h = o.value("height", 0.0);
            double px = x, py = y;
            if (o.contains("gid")) // a tile object: (x, y) is its bottom-left corner
                px = x + w / 2, py = y - h / 2;
            else if (!o.value("point", false) && !o.contains("polygon") && !o.contains("polyline"))
                px = x + w / 2, py = y + h / 2;
            if (o.value("rotation", 0.0) != 0.0)
                warnings.push_back(where + ": warning: rotation ignored");

            json node{{"name", name}};
            const TypeInfo *type = cls.empty() ? nullptr : registry::find(cls.c_str());
            if (cls.empty())
                node["type"] = "Marker2D"; // a point or a shape without a class
            else if (type && cls == type->name)
                node["type"] = cls;
            else
                node["instance"] = cls; // a scene (the scene converter checks that it exists)
            node["parent"] = layerNode;
            json props{{"position", json::array({px, py})}};
            if (o.contains("properties") && o["properties"].is_array())
                for (const json &p : o["properties"])
                {
                    const std::string pname = p.value("name", ""), ptype = p.value("type", "string");
                    const json &v = p.contains("value") ? p["value"] : json();
                    if (ptype == "color")
                    {
                        // Tiled writes "#aarrggbb" (or "#rrggbb"; "" when unset).
                        std::string c = v.is_string() ? v.get<std::string>() : "";
                        props[pname] = c.size() == 9 ? "#" + c.substr(3) : c;
                    }
                    else if (ptype == "object")
                    {
                        const int target = v.is_number_integer() ? v.get<int>() : 0;
                        auto found = objectPaths.find(target);
                        if (found == objectPaths.end())
                        {
                            errors.push_back(where + ": error: property '" + pname + "' points at no object");
                            continue;
                        }
                        props[pname] = "../../" + found->second; // from layer/name, up to the root
                    }
                    else if (ptype == "class")
                        errors.push_back(where + ": error: property '" + pname + "' is a class; use plain "
                                                 "properties (int, float, bool, string, colour, object)");
                    else
                        props[pname] = v;
                }
            node["props"] = props;
            nodes.push_back(node);
        }
    }
    if (errors.size() > errorsBefore)
        return false;
    // The map data: only the layers with tiles.
    out.layers.erase(std::remove_if(out.layers.begin(), out.layers.end(), [](const MapLayer &l) { return l.width < 0; }),
                     out.layers.end());
    out.sceneJson = json{{"nodes", nodes}}.dump(2);
    return true;
}

std::vector<std::pair<std::string, std::string>> mapScenes(const std::string &root)
{
    std::vector<std::pair<std::string, std::string>> scenes;
    for (const std::string &file : findMapFiles(root))
    {
        std::vector<MapTileSet> sets;
        std::vector<std::string> errors, warnings;
        ConvertedMap m;
        if (convertMapFile(root, file, m, sets, errors, warnings, /*withImages=*/false))
            scenes.push_back({m.name, m.sceneJson});
    }
    return scenes;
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

std::vector<uint16_t> layerChunks(const MapLayer &layer)
{
    constexpr int N = map_chunks::SIZE;
    const int cols = (layer.width + N - 1) / N, rows = (layer.height + N - 1) / N;
    std::vector<uint16_t> out(size_t(cols) * rows * map_chunks::CELLS, 0);
    for (int y = 0; y < layer.height; y++)
        for (int x = 0; x < layer.width; x++)
            out[size_t((y / N) * cols + x / N) * map_chunks::CELLS + (y % N) * N + x % N] =
                layer.cells[size_t(y) * layer.width + x];
    return out;
}

std::string mapsToCpp(const std::vector<MapTileSet> &tileSets, const std::vector<ConvertedMap> &maps,
                      std::vector<uint8_t> *chunkFile)
{
    std::vector<BakedArt> images;
    for (const MapTileSet &t : tileSets)
        images.push_back(t.image);
    std::ostringstream o;
    o << artToCpp(images); // dlArt0.. are the tile sets' images, in order
    o << "\n// Tile sets and map layers (docs/learning/tilemaps.html), from the maps folder.\n"
         "#include \"duality/core/hash.h\"\n#include \"duality/render/2d/tile_map_data.h\"\n";
    for (size_t i = 0; i < tileSets.size(); i++)
    {
        const MapTileSet &t = tileSets[i];
        const std::string id = std::to_string(i);
        // Animations: each one's frames, then the list.
        for (size_t a = 0; a < t.animations.size(); a++)
        {
            o << "static const TileAnimationFrame dlTileFrames" << id << "_" << a << "[] = {";
            for (const TileAnimationFrame &f : t.animations[a].frames)
                o << "{" << f.tile << ", " << f.duration << "}, ";
            o << "};\n";
        }
        if (!t.animations.empty())
        {
            o << "static const TileAnimation dlTileAnimations" << id << "[] = {\n";
            for (size_t a = 0; a < t.animations.size(); a++)
            {
                int period = 0;
                for (const TileAnimationFrame &f : t.animations[a].frames)
                    period += f.duration;
                o << "    {" << t.animations[a].tile << ", " << t.animations[a].frames.size() << ", " << period
                  << ", dlTileFrames" << id << "_" << a << "},\n";
            }
            o << "};\n";
        }
        // Custom data: each layer's values, then the list.
        for (size_t d = 0; d < t.customData.size(); d++)
        {
            const MapCustomDataLayer &c = t.customData[d];
            if (c.type == CustomDataType::String)
            {
                o << "static const char *const dlTileStrings" << id << "_" << d << "[] = {";
                for (const std::string &s : c.strings)
                    o << json(s).dump() << ", "; // a C string literal (JSON escapes are C's)
            }
            else
            {
                o << "static const int32_t dlTileValues" << id << "_" << d << "[] = {";
                for (int32_t v : c.values)
                    o << v << ", ";
            }
            o << "};\n";
        }
        if (!t.customData.empty())
        {
            static const char *TYPES[] = {"Int", "Bool", "Fx12", "String"};
            o << "static const TileCustomDataLayer dlTileData" << id << "[] = {\n";
            for (size_t d = 0; d < t.customData.size(); d++)
            {
                const MapCustomDataLayer &c = t.customData[d];
                const bool text = c.type == CustomDataType::String;
                o << "    {" << json(c.name).dump() << ", core::hashName(" << json(c.name).dump()
                  << "), CustomDataType::" << TYPES[int(c.type)] << ", "
                  << (text ? std::string("nullptr") : "dlTileValues" + id + "_" + std::to_string(d)) << ", "
                  << (text ? "dlTileStrings" + id + "_" + std::to_string(d) : std::string("nullptr")) << "},\n";
            }
            o << "};\n";
        }
        // Collision shapes: all of them, tile by tile, and where each tile's begin.
        if (!t.collision.empty())
        {
            o << "static const TileCollisionShape dlTileShapes" << id << "[] = {\n";
            for (const MapTileCollisionShape &c : t.collision)
            {
                o << "    {" << c.points.size() << ", " << (c.oneWay ? "true" : "false") << ", "
                  << (c.box ? "true" : "false") << ", " << (c.area ? "true" : "false") << ", " << c.radius << ", {";
                for (const auto &p : c.points)
                    o << "{" << p[0] << ", " << p[1] << "}, ";
                o << "}},\n";
            }
            o << "};\nstatic const uint16_t dlTileFirstShape" << id << "[] = {";
            for (int k : t.firstShape)
                o << k << ", ";
            o << "};\n";
        }
        o << "static TileSet dlTileSet" << i << "(\"" << t.name << "\", dlArt" << i << ", " << t.tileSize << ", "
          << t.columns << ", " << t.tileCount;
        if (!t.animations.empty() || !t.customData.empty() || !t.collision.empty())
        {
            o << ", TileSetTables{";
            if (!t.animations.empty())
                o << ".animations = dlTileAnimations" << id << ", .animationCount = " << t.animations.size() << ", ";
            if (!t.customData.empty())
                o << ".customData = dlTileData" << id << ", .customDataCount = " << t.customData.size() << ", ";
            if (!t.collision.empty())
                o << ".shapes = dlTileShapes" << id << ", .firstShape = dlTileFirstShape" << id;
            o << "}";
        }
        o << ");\n";
    }
    int n = 0;
    for (const ConvertedMap &m : maps)
        for (const MapLayer &l : m.layers)
        {
            o << "\n// " << l.name << ": " << l.width << "x" << l.height << " tiles\n";
            if (chunkFile && isLayerStreamed(l.width, l.height, m.stream))
            {
                // Streamed: its chunks in the file (little-endian, as both the DS and the PC read them).
                const size_t offset = chunkFile->size();
                const std::vector<uint16_t> chunks = layerChunks(l);
                for (uint16_t c : chunks)
                {
                    chunkFile->push_back(uint8_t(c & 0xFF));
                    chunkFile->push_back(uint8_t(c >> 8));
                }
                o << "static uint8_t dlMapSlots" << n << "[" << chunks.size() / map_chunks::CELLS << "] = {};\n";
                o << "static TileMapData dlMap" << n << "(\"" << l.name << "\", dlTileSet" << l.tileSet << ", "
                  << l.width << ", " << l.height << ", " << offset << "u, dlMapSlots" << n << ");\n";
                n++;
                continue;
            }
            o << "static const uint16_t dlMapCells" << n << "[] = {";
            for (size_t k = 0; k < l.cells.size(); k++)
                o << (k % 16 == 0 ? "\n    " : " ") << l.cells[k] << ",";
            o << "\n};\n";
            o << "static TileMapData dlMap" << n << "(\"" << l.name << "\", dlTileSet" << l.tileSet << ", " << l.width
              << ", " << l.height << ", dlMapCells" << n << ");\n";
            n++;
        }
    if (chunkFile && !chunkFile->empty())
        o << "\n// The chunks of streamed layers that are in RAM.\n"
             "#include \"duality/render/2d/map_chunk_cache.h\"\n"
             "static uint16_t dlMapChunks[DL_MAP_CHUNKS][map_chunks::CELLS];\n"
             "static const MapChunkMemory dlMapChunkMemory(dlMapChunks);\n";
    return o.str();
}

GeneratedCpp makeMapsCpp(const std::string &root, const std::string &streamOut)
{
    GeneratedCpp out;
    std::vector<MapTileSet> tileSets;
    std::vector<ConvertedMap> maps;
    for (const std::string &file : findMapFiles(root))
    {
        ConvertedMap m;
        if (convertMapFile(root, file, m, tileSets, out.errors, out.warnings))
            maps.push_back(std::move(m));
    }
    for (const MapTileSet &t : tileSets)
    {
        const Texture *existing = Texture::find((t.name + "/image").c_str());
        if (existing && t.name + "/image" == existing->name())
            out.errors.push_back(t.source + ": error: a texture named '" + t.name + "/image' exists already");
    }
    if (!out.ok())
        return out;
    std::vector<uint8_t> chunkFile;
    out.cpp = "// Generated by dlscene from the maps folder. Do not edit; edit the maps in Tiled.\n\n" +
              mapsToCpp(tileSets, maps, streamOut.empty() ? nullptr : &chunkFile);
    if (!streamOut.empty())
    {
        const std::filesystem::path file = utf8Path(streamOut + "/" + map_chunks::FILE);
        std::error_code ec;
        if (chunkFile.empty())
            std::filesystem::remove(file, ec);
        else
        {
            // Rewritten only when it changes, so the ROM's files keep their time.
            std::ifstream in(file, std::ios::binary);
            const std::vector<uint8_t> old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            in.close();
            if (old != chunkFile)
            {
                std::filesystem::create_directories(file.parent_path(), ec);
                std::ofstream f(file, std::ios::binary);
                f.write(reinterpret_cast<const char *>(chunkFile.data()), std::streamsize(chunkFile.size()));
                if (!f)
                    out.errors.push_back(utf8Text(file) + ": error: can't write the streamed maps' chunks");
                else
                    out.report.push_back("  " + std::string(map_chunks::FILE) + ": " +
                                         std::to_string(chunkFile.size() / 1024) + " KB of streamed map chunks");
            }
        }
    }
    return out;
}
