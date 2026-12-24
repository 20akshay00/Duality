#include "duality/nodes/2d/navigation/navigation_region2d.h"
#include "duality/nodes/tree/idle_frames.h"

#include "duality/nodes/tree/scene_tree.h"
#include "duality/core/navigation/navigation_cost.h"
#include "duality/platform/platform.h"

#include <cstring>

DL_TYPE(NavigationRegion2D,
        DL_FIELD(tileMap),
        DL_FIELD(collisionMask),
        DL_FIELD(expansionsPerFrame));

namespace {
NavigationRegion2D *regionsInTrees = nullptr;
}

// A region destroyed while in a tree leaves it in ~Node, which can no longer call this class's
// engineExitTree: it leaves the list here, or the list keeps a dangling pointer.
NavigationRegion2D::~NavigationRegion2D()
{
    leaveRegionList();
    queue_.clear();
    delete[] bits_;
}

void NavigationRegion2D::engineEnterTree()
{
    nextRegion_ = regionsInTrees;
    regionsInTrees = this;
}

void NavigationRegion2D::engineExitTree()
{
    queue_.clear();
    leaveRegionList();
}

void NavigationRegion2D::leaveRegionList()
{
    for (NavigationRegion2D **link = &regionsInTrees; *link; link = &(*link)->nextRegion_)
        if (*link == this)
        {
            *link = nextRegion_;
            break;
        }
    nextRegion_ = nullptr;
}

NavigationRegion2D *NavigationRegion2D::only(const SceneTree *tree)
{
    NavigationRegion2D *found = nullptr;
    for (NavigationRegion2D *r = regionsInTrees; r; r = r->nextRegion_)
        if (r->tree() == tree)
        {
            DL_ASSERT(!found, "several NavigationRegion2Ds ('%s', '%s'): set the agent's region", found->name(),
                      r->name());
            found = r;
        }
    return found;
}

bool NavigationRegion2D::hasGrid()
{
    const TileMapData *map = tileMap ? tileMap->map() : nullptr;
    // A changeable layer's map keeps its address when it is replaced by one of another size.
    if (map != builtFrom_ || (map && (map->width() != grid_.width() || map->height() != grid_.height())))
        build();
    else if (const CellChanges *changes = map ? map->changes() : nullptr; changes && changes->latest() != changesRead_)
    {
        if (changes->knownSince(changesRead_))
            changes->forEachSince(changesRead_, [&](const MapCellRect &cells) { readWalls(cells); });
        else
            readWalls({0, 0, map->width(), map->height()});
        changesRead_ = changes->latest();
    }
    return builtFrom_ != nullptr;
}

void NavigationRegion2D::build()
{
    queue_.clear(); // waiting requests name cells of the old grid; their agents ask again
    gridsBuilt_++;
    builtFrom_ = tileMap ? tileMap->map() : nullptr;
    if (!builtFrom_)
    {
        grid_ = NavigationGrid();
        return;
    }
    const TileMapData &map = *builtFrom_;
    const int bytes = NavigationGrid::bitBytes(map.width(), map.height());
    if (bytes > bitBytes_)
    {
        delete[] bits_;
        bits_ = new uint8_t[size_t(bytes)];
        bitBytes_ = bytes;
    }
    std::memset(bits_, 0, size_t(bytes));
    grid_ = NavigationGrid(map.width(), map.height(), bits_);
    SearchMemory::shared().reserve(grid_.nodeCount());
    cellSize_ = map.tileSet().tileSize();
    changesRead_ = map.changes() ? map.changes()->latest() : 0;
    readWalls({0, 0, map.width(), map.height()});
}

void NavigationRegion2D::readWalls(const MapCellRect &cells)
{
    const TileMapData &map = *builtFrom_;
    const TileMapLayer &layer = *tileMap;
    if (!layer.collisionEnabled || !(layer.collisionLayer & collisionMask))
        return;
    bool added = false, opened = false;
    int lastTile = -1; // neighbours mostly hold the same tile: its answer is kept
    bool wall = false;
    for (int y = cells.row; y < cells.row + cells.rows; ++y)
        for (int x = cells.col; x < cells.col + cells.cols; ++x)
        {
            const int tile = tile_cell::tile(map.cell(x, y));
            if (tile != lastTile)
            {
                lastTile = tile;
                wall = false;
                const TileCollisionShape *first = nullptr;
                const int shapes = map.tileSet().collisionShapes(tile, first);
                for (int k = 0; k < shapes; ++k)
                    wall = wall || !first[k].area; // an area shape blocks no one
            }
            if (wall == grid_.blocked(x, y))
                continue;
            grid_.setBlocked(x, y, wall);
            (wall ? added : opened) = true;
        }
    wallsAdded_ += added;
    wallsOpened_ += opened;
}

int NavigationRegion2D::cellAt(Vector2 world) const
{
    const Vector2 local = world - origin();
    int x = local.x.floorToInt() / cellSize_, y = local.y.floorToInt() / cellSize_;
    x = local.x < 0 ? -1 : x; // left of or above the grid: clamped below
    y = local.y < 0 ? -1 : y;
    x = x < 0 ? 0 : x >= grid_.width() ? grid_.width() - 1 : x;
    y = y < 0 ? 0 : y >= grid_.height() ? grid_.height() - 1 : y;
    return grid_.node(x, y);
}

Vector2 NavigationRegion2D::cellCentre(int cell) const
{
    const fx12 half = fx12(cellSize_) / 2;
    return origin() + Vector2{fx12(grid_.nodeX(cell) * cellSize_) + half, fx12(grid_.nodeY(cell) * cellSize_) + half};
}

void NavigationRegion2D::request(NavigationRequest &request, Vector2 from, Vector2 to)
{
    DL_ASSERT(hasGrid(), "'%s': no grid (set tileMap to a TileMapLayer with a map)", name());
    queue_.submit(request, cellAt(from), cellAt(to));
}

void NavigationRegion2D::finishAll()
{
    if (!hasGrid())
        return;
    while (!queue_.idle())
        queue_.process(1 << 20);
}

void NavigationRegion2D::engineProcess()
{
    if (!hasGrid())
        return;
    const uint32_t t0 = platform::ticks(); // for the frame-time overlay's "nav" row
    const int units = queue_.process(expansionsPerFrame);
    navigationFrameCost.ticks += platform::ticks() - t0;
    navigationFrameCost.units += uint32_t(units);
    if (units > 0)
        idle_frames::requestFrame(); // a search under way
}
