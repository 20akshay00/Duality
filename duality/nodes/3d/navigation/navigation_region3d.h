// NavigationRegion3D: where agents may walk or fly in a 3D level, and the queues that find their
// paths (G12b, docs/engine-gaps-plan.md). Its grid is baked on the PC from the level's static bodies
// (asset_pipeline/navigation/navigation_baker.h) into the generated scenes.cpp; the region finds its
// bake by "<scene>:<its path>" on its first frame. The editor bakes in memory and calls useBake().
//
// One grid per way of moving (NavigationHeightGrid: walkers need WALKABLE and the step limit, fliers
// FLYABLE) over the same arrays, each with its own queue; the queues share SearchMemory::shared()
// and its `user` keeps their searches from interleaving. Heights stay where the bake put them; the
// flags are copied to RAM once, so setBlocked() can close cells.

#pragma once

#include "duality/core/navigation/navigation_bake.h"
#include "duality/core/navigation/navigation_height_grid.h"
#include "duality/core/navigation/navigation_queue.h"
#include "duality/nodes/3d/node3d.h"

/// How a `NavigationAgent3D` moves: on the ground or in the air.
enum class NavigationMode3D : uint8_t
{
    /// On the floor: up ramps and stairs no steeper than the region allows, around walls.
    Walk,
    /// At the region's `flyHeight`, over anything lower: the cells free at that height.
    Fly,
};

DL_ENUM(NavigationMode3D,
        DL_ENUM_VALUE(NavigationMode3D, Walk),
        DL_ENUM_VALUE(NavigationMode3D, Fly))

/// Where enemies may walk or fly in a 3D level: a grid of cells over the ground that its
/// `NavigationAgent3D`s find paths through.
///
/// Place it at the level's corner with the lowest x and z: the grid runs `columns` cells along x and
/// `rows` along z from there, each `cellSize` metres square. Rotation and scale are ignored.
///
/// The build bakes the grid from the scene's `StaticBody3D`s on `collisionMask` (their meshes and
/// shapes). A cell is walkable where a ray straight down its middle finds a floor no steeper than
/// `maxSlope`, with `agentHeight` of room above it and no wall within `agentRadius`; an agent may step
/// between neighbours whose floors differ by at most `maxStep` (so stairs work, a ledge doesn't). A
/// cell is flyable where nothing solid comes within `agentRadius` of its middle at `flyHeight`. Where
/// the bake is wrong (a gap a door will close, a ledge enemies should keep off), paint `overrides`
/// in the editor. Bodies that move at run time are not part of the bake: close their cells with
/// `setBlocked()`.
///
/// One radius serves the whole region: a larger enemy needs a second region. Floors above each other
/// (a bridge over a path) are not supported: the bake keeps the highest.
///
/// Each cell costs 2 bytes of ROM and 1 of RAM (a 64x64 grid: 8 KB and 4 KB), and the game's one
/// search memory 16 bytes per cell of the largest region, its columns counted rounded up to a power
/// of two (128x128: 256 KB).
class NavigationRegion3D : public Node3D
{
    DL_NODE(NavigationRegion3D, Node3D)

public:
    /// The side of one cell, in metres. Smaller follows the level closer but costs more memory and
    /// search time; about the agents' radius works well.
    /// @range 0.1 4 0.05
    /// @group Grid
    fx12 cellSize = 0.5;
    /// Cells along x.
    /// @range 1 128 1
    /// @group Grid
    int columns = 32;
    /// Cells along z.
    /// @range 1 128 1
    /// @group Grid
    int rows = 32;
    /// The agents' radius, in metres: walls are kept this far from a walkable cell's middle.
    /// @range 0 4 0.01
    /// @group Agent
    fx12 agentRadius = 0.3;
    /// The agents' height, in metres: the room a walkable cell needs above its floor.
    /// @range 0.1 8 0.05
    /// @group Agent
    fx12 agentHeight = 1.6;
    /// The tallest step between neighbouring cells an agent walks up or down, in metres.
    /// @range 0 2 0.01
    /// @group Agent
    fx12 maxStep = 0.3;
    /// The steepest floor that is still walkable, in degrees.
    /// @range 0 89 1
    /// @group Agent
    int maxSlope = 4096; // binary radians: 45 degrees
    /// The height fliers keep, in metres above the region's position.
    /// @range 0 32 0.1
    /// @group Agent
    fx12 flyHeight = 2;
    /// The bodies on these physics layers are what the bake sees.
    /// @flags layers
    /// @group Bake
    int collisionMask = 1;
    /// Cells forced open or closed after the bake, painted with the editor's brush: one rectangle a
    /// line, "column row columns rows" and then walk, fly, both or none.
    /// @multiline
    /// @group Bake
    const char *overrides = "";
    /// Steps of path finding work per frame, shared by every agent of the region. A step costs about 4
    /// to 5 microseconds on the DS, so the default 200 keeps path finding under 1 ms of the frame.
    /// @range 16 2000 1
    int expansionsPerFrame = 200;

    NavigationRegion3D();
    ~NavigationRegion3D() override;

    /// Whether the grid exists (its bake was found).
    bool hasGrid();
    /// The grid an agent moving this way searches (call hasGrid() first).
    const NavigationHeightGrid &grid(NavigationMode3D mode) const { return mode == NavigationMode3D::Fly ? fly_ : walk_; }
    /// The bake in use, or nullptr.
    const NavigationBake *bake() const { return bake_; }
    /// The cell under a world position (x and z), clamped to the grid.
    int cellAt(Vector3 world) const;
    /// A cell's middle in the world: on its floor for walkers, at `flyHeight` for fliers.
    Vector3 cellCentre(int cell, NavigationMode3D mode) const;
    /// A cell's floor height in the world, in metres.
    fx12 floorY(int cell) const;
    /// The grid's corner in the world (x and z), and the height its floors are measured from.
    Vector3 origin() const { return globalPosition(); }

    /// Closes the cells from (`column`, `row`), `width` by `depth` of them, or opens them again (back
    /// to what the bake found): a door shut or opened, a bridge raised. The next search sees it.
    void setBlocked(int column, int row, int width, int depth, bool blocked);

    /// Queues a path search from one world position to another; `request.state` says when it is done.
    void request(NavigationRequest &request, Vector3 from, Vector3 to, NavigationMode3D mode);
    /// Takes a request out of the queue it was given to.
    void cancel(NavigationRequest &request, NavigationMode3D mode);
    /// Runs the queues until they are empty, ignoring the budget (the editor's path preview, tests).
    void finishAll();

    // The editor's and the tests' bake, in place of the generated one (nullptr: look it up again).
    // `bake` must outlive its use here.
    void useBake(const NavigationBake *bake);
    // The name its generated bake has: "<scene>:<path from the scene's root>", or "" outside a scene.
    static void bakeName(const Node &region, char *out, int size);

    // The scene's region, for agents that name none.
    static NavigationRegion3D *only(const SceneTree *tree);

    // Bakes a region that has no generated bake, from the tree it is in: the PC host and the editor,
    // which convert scenes as they run, set it (asset_pipeline/navigation/navigation_baker.h,
    // bakeLive). nullptr on the DS, where a missing bake is an error.
    static inline const NavigationBake *(*bakeMissing)(NavigationRegion3D &region) = nullptr;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override;

private:
    void build(const NavigationBake *bake);
    // Takes this region out of the list of regions in trees (when absent, does nothing).
    void leaveRegionList();
    void viewGrids(); // walk_ and fly_ over bake_ and flags_, with maxStep as it is now

    const NavigationBake *bake_ = nullptr;
    bool given_ = false;   // useBake() chose the bake
    bool looked_ = false;  // the generated bake was looked for
    NavigationHeightGrid walk_, fly_;
    NavigationQueue<NavigationHeightGrid> walkQueue_, flyQueue_;
    uint8_t *flags_ = nullptr;
    int flagBytes_ = 0;
    int maxStepUnits_ = 0;
    fx12 builtMaxStep_;    // maxStep when the views were made
    bool flyFirst_ = false; // whose queue goes first this frame
    NavigationRegion3D *nextRegion_ = nullptr; // the list of regions in trees
};
