#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/nodes/tree/idle_frames.h"

#include "duality/core/hash.h"
#include "duality/core/navigation/navigation_cost.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/platform.h"

#include <cstdio>
#include <cstring>

DL_TYPE(NavigationRegion3D,
        DL_FIELD(cellSize),
        DL_FIELD(columns),
        DL_FIELD(rows),
        DL_FIELD(agentRadius),
        DL_FIELD(agentHeight),
        DL_FIELD(maxStep),
        DL_ANGLE(maxSlope),
        DL_FIELD(flyHeight),
        DL_FIELD(collisionMask),
        DL_FIELD(overrides),
        DL_FIELD(expansionsPerFrame));

namespace {
NavigationRegion3D *regionsInTrees = nullptr;
}

NavigationRegion3D::NavigationRegion3D()
    : walkQueue_(walk_, SearchMemory::shared()), flyQueue_(fly_, SearchMemory::shared())
{
}

// A region destroyed while in a tree leaves it in ~Node, which can no longer call this class's
// engineExitTree: it leaves the list here, or the list keeps a dangling pointer.
NavigationRegion3D::~NavigationRegion3D()
{
    leaveRegionList();
    walkQueue_.clear();
    flyQueue_.clear();
    delete[] flags_;
}

void NavigationRegion3D::engineEnterTree()
{
    nextRegion_ = regionsInTrees;
    regionsInTrees = this;
}

void NavigationRegion3D::engineExitTree()
{
    walkQueue_.clear();
    flyQueue_.clear();
    leaveRegionList();
}

void NavigationRegion3D::leaveRegionList()
{
    for (NavigationRegion3D **link = &regionsInTrees; *link; link = &(*link)->nextRegion_)
        if (*link == this)
        {
            *link = nextRegion_;
            break;
        }
    nextRegion_ = nullptr;
}

NavigationRegion3D *NavigationRegion3D::only(const SceneTree *tree)
{
    NavigationRegion3D *found = nullptr;
    for (NavigationRegion3D *r = regionsInTrees; r; r = r->nextRegion_)
        if (r->tree() == tree)
        {
            DL_ASSERT(!found, "several NavigationRegion3Ds ('%s', '%s'): set the agent's region", found->name(),
                      r->name());
            found = r;
        }
    return found;
}

void NavigationRegion3D::bakeName(const Node &region, char *out, int size)
{
    out[0] = 0;
    const SceneTree *t = region.tree();
    const SceneData *scene = t ? t->currentScene() : nullptr;
    if (!scene || !t->root())
        return;
    // The path from the scene's root, built backwards from the region.
    const Node *chain[32];
    int depth = 0;
    for (const Node *n = &region; n && n != t->root(); n = n->parent())
    {
        DL_ASSERT(depth < 32, "'%s': more than 32 levels below the scene's root", region.name());
        chain[depth++] = n;
    }
    int at = std::snprintf(out, size_t(size), "%s:", scene->name);
    if (depth == 0)
        at += std::snprintf(out + at, size_t(size - at), ".");
    for (int i = depth - 1; i >= 0 && at < size; --i)
        at += std::snprintf(out + at, size_t(size - at), i == depth - 1 ? "%s" : "/%s", chain[i]->name());
}

void NavigationRegion3D::useBake(const NavigationBake *bake)
{
    given_ = bake != nullptr;
    looked_ = false;
    build(bake);
}

bool NavigationRegion3D::hasGrid()
{
    if (!given_ && !looked_ && tree())
    {
        looked_ = true;
        char name[160];
        bakeName(*this, name, sizeof name);
        const NavigationBake *found = name[0] ? NavigationBake::find(core::hashName(name)) : nullptr;
        if (!found && bakeMissing)
            found = bakeMissing(*this);
        DL_ASSERT(found || tree()->editorMode(), "'%s': no baked grid named '%s' (rebuild the game)", this->name(),
                  name);
        build(found);
    }
    if (bake_ && maxStep != builtMaxStep_)
    {
        // maxStep changed after the build (the editor's inspector): the walkers' view follows it.
        walkQueue_.clear();
        viewGrids();
    }
    return bake_ != nullptr;
}

void NavigationRegion3D::build(const NavigationBake *bake)
{
    walkQueue_.clear(); // waiting requests name cells of the old grid; their agents ask again
    flyQueue_.clear();
    bake_ = bake;
    if (!bake)
    {
        walk_ = fly_ = NavigationHeightGrid();
        return;
    }
    DL_ASSERT(bake->width == columns && bake->height == rows,
              "'%s': the bake is %dx%d cells, the region %dx%d (rebuild the game)", name(), bake->width,
              bake->height, columns, rows);
    const int cells = bake->height << NavigationGrid::strideShift(bake->width);
    if (cells > flagBytes_)
    {
        delete[] flags_;
        flags_ = new uint8_t[size_t(cells)];
        flagBytes_ = cells;
    }
    std::memcpy(flags_, bake->flags, size_t(cells));
    viewGrids();
    SearchMemory::shared().reserve(walk_.nodeCount());
}

void NavigationRegion3D::viewGrids()
{
    const int units = (maxStep / bake_->heightStep).roundToInt();
    builtMaxStep_ = maxStep;
    maxStepUnits_ = units > NavigationHeightGrid::NO_STEP_LIMIT ? NavigationHeightGrid::NO_STEP_LIMIT : units;
    walk_ = NavigationHeightGrid(bake_->width, bake_->height, bake_->heights, flags_, nav_cell::WALKABLE,
                                 maxStepUnits_);
    fly_ = NavigationHeightGrid(bake_->width, bake_->height, bake_->heights, flags_, nav_cell::FLYABLE,
                                NavigationHeightGrid::NO_STEP_LIMIT);
}

int NavigationRegion3D::cellAt(Vector3 world) const
{
    const Vector3 local = world - origin();
    const int w = walk_.width(), h = walk_.height();
    int x = local.x < 0 ? 0 : (local.x / cellSize).toInt();
    int z = local.z < 0 ? 0 : (local.z / cellSize).toInt();
    x = x >= w ? w - 1 : x;
    z = z >= h ? h - 1 : z;
    return walk_.node(x, z);
}

fx12 NavigationRegion3D::floorY(int cell) const
{
    return origin().y + bake_->floorY + bake_->heightStep * walk_.floorUnits(cell);
}

Vector3 NavigationRegion3D::cellCentre(int cell, NavigationMode3D mode) const
{
    const fx12 half = cellSize / 2;
    const Vector3 o = origin();
    const fx12 y = mode == NavigationMode3D::Fly ? o.y + flyHeight : floorY(cell);
    return {o.x + cellSize * walk_.nodeX(cell) + half, y, o.z + cellSize * walk_.nodeY(cell) + half};
}

void NavigationRegion3D::setBlocked(int column, int row, int width, int depth, bool blocked)
{
    if (!hasGrid())
        return;
    for (int z = row; z < row + depth; ++z)
        for (int x = column; x < column + width; ++x)
            if (walk_.inside(x, z))
                walk_.setClosed(x, z, blocked);
}

void NavigationRegion3D::request(NavigationRequest &request, Vector3 from, Vector3 to, NavigationMode3D mode)
{
    DL_ASSERT(hasGrid(), "'%s': no baked grid", name());
    (mode == NavigationMode3D::Fly ? flyQueue_ : walkQueue_).submit(request, cellAt(from), cellAt(to));
}

void NavigationRegion3D::cancel(NavigationRequest &request, NavigationMode3D mode)
{
    (mode == NavigationMode3D::Fly ? flyQueue_ : walkQueue_).cancel(request);
}

void NavigationRegion3D::finishAll()
{
    if (!hasGrid())
        return;
    while (!walkQueue_.idle() || !flyQueue_.idle())
    {
        walkQueue_.process(1 << 20);
        flyQueue_.process(1 << 20);
    }
}

void NavigationRegion3D::engineProcess()
{
    if (!hasGrid())
        return;
    const uint32_t t0 = platform::ticks(); // for the frame-time overlay's "nav" row
    // One budget for both queues; they take turns going first, so neither waits on the other for long.
    NavigationQueue<NavigationHeightGrid> &first = flyFirst_ ? flyQueue_ : walkQueue_;
    NavigationQueue<NavigationHeightGrid> &second = flyFirst_ ? walkQueue_ : flyQueue_;
    flyFirst_ = !flyFirst_;
    int units = first.process(expansionsPerFrame);
    units += second.process(expansionsPerFrame - units);
    navigationFrameCost.ticks += platform::ticks() - t0;
    navigationFrameCost.units += uint32_t(units);
    if (units > 0)
        idle_frames::requestFrame(); // a search under way
}
