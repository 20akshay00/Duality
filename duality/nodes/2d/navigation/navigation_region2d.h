// NavigationRegion2D: where agents may walk on a top-down tile map, and the queue that finds
// their paths (G12a, docs/engine-gaps-plan.md). Its grid is the tile map's: one cell per tile,
// blocked where the tile has a collision shape on a layer in `collisionMask`. Nothing to bake.
//
// The grid's bits (one per tile) are allocated when it is built, on its first frame, and
// again only when the tile map is given a larger map; searches use SearchMemory::shared().
//
// A layer whose cells change (TileMapLayer::changeableCells): hasGrid() brings the changed cells' bits up to
// date and counts the walls added and opened. A search under way goes on over the changed grid (starting it
// again would never end while a game changes a cell every frame); the agent checks its path afterwards.

#pragma once

#include "duality/core/navigation/navigation_grid.h"
#include "duality/core/navigation/navigation_queue.h"
#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/object/node_ref.h"

/// Where enemies may walk on a top-down tile map: the cells its `NavigationAgent2D`s find paths through.
///
/// Add one to a level beside its `TileMapLayer` and point `tileMap` at it. Every tile with a collision
/// shape on a layer in `collisionMask` is a wall, whatever the shape's size: a cell is open or blocked,
/// nothing between. There is nothing to bake; swapping the layer's map rebuilds the grid.
///
/// When the game changes the layer's cells (`TileMapLayer`, `changeableCells`), the grid follows. An agent
/// whose way a new wall crosses finds another path, and one that found no path tries again once a wall
/// opens. An agent that has a path keeps to it when a shorter one opens.
///
/// For top-down maps: side-view maps with gravity and jumps need more than a path around walls.
///
/// Paths are found a few at a time: each frame the region spends at most `expansionsPerFrame` steps of
/// work on the agents' requests, in the order they came. When many enemies set out at once, the last
/// ones start moving a few frames later instead of the game slowing down. A path has at most 32
/// corners; a longer one is found again on the way.
///
/// A grid takes one bit per tile (a 64x64-tile map, 512 bytes), and the game's one search memory 16
/// bytes per tile of the largest region (64 KB for 64x64), its width counted rounded up to a power of
/// two (a 40x30 map counts as 64x30). That rounded size may be at most 65534 tiles.
class NavigationRegion2D : public Node
{
    DL_NODE(NavigationRegion2D, Node)

public:
    /// The tile map layer whose walls agents go around.
    NodeRef<TileMapLayer> tileMap;
    /// Tiles with a shape on these physics layers are walls (the layer's `collisionLayer` must share a bit).
    /// @flags layers
    int collisionMask = 1;
    /// Steps of path finding work per frame, shared by every agent of the region. Higher finds paths
    /// sooner but costs more of the frame: a step costs about 4 to 5 microseconds on the DS, so the
    /// default 200 keeps path finding under 1 ms of the 16.7 ms frame.
    /// @range 16 2000 1
    int expansionsPerFrame = 200;

    NavigationRegion2D() : queue_(grid_, SearchMemory::shared()) {}
    ~NavigationRegion2D() override;

    /// Whether the grid exists (the tile map is set and has a map).
    bool hasGrid();
    /// The grid: one cell per tile, blocked or open (call hasGrid() first: it builds the grid).
    const NavigationGrid &grid() const { return grid_; }
    // What agents compare to notice that the map changed (navigation_agent2d.cpp): each goes up when a wall is
    // added, when one opens, and when the grid is another map's (paths name cells of the old one).
    uint32_t wallsAdded() const { return wallsAdded_; }
    uint32_t wallsOpened() const { return wallsOpened_; }
    uint32_t gridsBuilt() const { return gridsBuilt_; }
    /// A tile's size in pixels.
    int cellSize() const { return cellSize_; }
    /// The cell under a world position, clamped to the grid.
    int cellAt(Vector2 world) const;
    /// A cell's centre in the world.
    Vector2 cellCentre(int cell) const;

    /// Queues a path search from one world position to another; `request.state` says when it is done.
    void request(NavigationRequest &request, Vector2 from, Vector2 to);
    /// Takes a request out of the queue.
    void cancel(NavigationRequest &request) { queue_.cancel(request); }
    /// Runs the queue until it is empty, ignoring the budget (the editor's path preview, tests).
    void finishAll();

    // The scene's regions, for agents that name none.
    static NavigationRegion2D *only(const SceneTree *tree);

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override;

private:
    void build();
    // Sets the cells of a rectangle to walls or open, as the map has them now.
    void readWalls(const MapCellRect &cells);
    // Takes this region out of the list of regions in trees (when absent, does nothing).
    void leaveRegionList();
    // The grid's top-left corner in the world: the tile map's.
    Vector2 origin() const { return tileMap ? tileMap->globalPosition() : Vector2{}; }

    NavigationGrid grid_;
    NavigationQueue<NavigationGrid> queue_;
    uint8_t *bits_ = nullptr;
    int bitBytes_ = 0;
    const TileMapData *builtFrom_ = nullptr;
    uint32_t changesRead_ = 0; // the last of the map's changes in the grid (CellChanges)
    uint32_t wallsAdded_ = 0, wallsOpened_ = 0, gridsBuilt_ = 0;
    int cellSize_ = 16;
    NavigationRegion2D *nextRegion_ = nullptr; // the list of regions in trees
};
