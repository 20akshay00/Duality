#include "duality/asset_pipeline/maps/runtime_maps.h"

RuntimeMaps::~RuntimeMaps()
{
    maps_.clear(); // before the tile sets they refer to
    tileSets_.clear();
}

void RuntimeMaps::load(const std::string &root, std::vector<std::string> &errors, std::vector<std::string> &warnings)
{
    Converted c;
    for (const std::string &path : findMapFiles(root))
    {
        ConvertedMap map;
        if (convertMapFile(root, path, map, c.tileSets, errors, warnings))
            c.maps.push_back(std::move(map));
    }
    adopt(std::move(c));
}

void RuntimeMaps::adopt(Converted c)
{
    std::vector<MapTileSet> &sets = c.tileSets;
    std::vector<ConvertedMap> &converted = c.maps;

    // The tile sets, as mapsToCpp writes them: image, tables, TileSet.
    std::vector<const TileSet *> setOf(sets.size(), nullptr);
    for (size_t i = 0; i < sets.size(); i++)
    {
        MapTileSet &s = sets[i];
        if (s.image.tiles.empty())
            continue; // read without its image (an earlier error)
        auto t = std::make_unique<RuntimeTileSet>();
        t->name = s.name;
        t->image = std::make_unique<RuntimeTexture>(std::move(s.image));
        for (const MapTileAnimation &a : s.animations)
            t->frames.push_back(a.frames);
        for (size_t a = 0; a < s.animations.size(); a++)
        {
            uint32_t period = 0;
            for (const TileAnimationFrame &f : t->frames[a])
                period += f.duration;
            t->animations.push_back(
                {uint16_t(s.animations[a].tile), uint16_t(t->frames[a].size()), period, t->frames[a].data()});
        }
        for (const MapTileCollisionShape &c : s.collision)
        {
            TileCollisionShape shape{};
            shape.pointCount = uint8_t(c.points.size());
            shape.oneWay = c.oneWay;
            shape.box = c.box;
            shape.area = c.area;
            shape.radius = uint16_t(c.radius);
            for (size_t p = 0; p < c.points.size() && p < 8; p++)
            {
                shape.points[p][0] = int16_t(c.points[p][0]);
                shape.points[p][1] = int16_t(c.points[p][1]);
            }
            t->shapes.push_back(shape);
        }
        for (int k : s.firstShape)
            t->firstShape.push_back(uint16_t(k));

        TileSetTables tables;
        if (!t->animations.empty())
        {
            tables.animations = t->animations.data();
            tables.animationCount = int(t->animations.size());
        }
        if (!t->shapes.empty())
        {
            tables.shapes = t->shapes.data();
            tables.firstShape = t->firstShape.data();
        }
        t->tileSet = std::make_unique<TileSet>(t->name.c_str(), t->image->texture(), s.tileSize, s.columns,
                                               s.tileCount, tables);
        setOf[i] = t->tileSet.get();
        tileSets_.push_back(std::move(t));
    }

    // The layers' data, and the maps' scenes (a map with a missing tile set is left out).
    for (ConvertedMap &m : converted)
    {
        bool complete = true;
        for (const MapLayer &l : m.layers)
            complete = complete && l.tileSet >= 0 && size_t(l.tileSet) < setOf.size() && setOf[size_t(l.tileSet)];
        if (!complete)
            continue;
        for (MapLayer &l : m.layers)
        {
            layers_.push_back(std::make_unique<MapLayer>(std::move(l)));
            const MapLayer &kept = *layers_.back();
            maps_.push_back(std::make_unique<TileMapData>(kept.name.c_str(), *setOf[size_t(kept.tileSet)], kept.width,
                                                          kept.height, kept.cells.data()));
        }
        scenes_.emplace_back(m.name, m.sceneJson);
    }
}

std::vector<std::string> RuntimeMaps::layerNames() const
{
    std::vector<std::string> out;
    for (const auto &l : layers_)
        out.push_back(l->name);
    return out;
}
