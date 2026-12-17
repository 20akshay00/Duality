// NavigationAgent3D: steers its parent CharacterBody3D along paths a NavigationRegion3D finds (G12b,
// docs/engine-gaps-plan.md); NavigationAgent2D's rules (search again only when the target moves
// more than `replanDistance` cells or the agent is stuck) in 3D. Distances are measured across the
// ground (x and z): a flier at its height reaches a target standing below it.

#pragma once

#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"

/// Walks or flies its parent `CharacterBody3D` to a target through a `NavigationRegion3D`'s grid.
///
/// The node for enemies that chase or patrol: give it a `target` position, or a `targetNode` to follow,
/// and it finds a path, moves the body along it with `moveAndSlide()` at `speed`, and emits `reached`
/// within `stoppingDistance` of the target (measured across the ground). When the target moves more
/// than `replanDistance` cells from where the path led, it finds a new one.
///
///     { "name": "Agent", "type": "NavigationAgent3D", "props": { "targetNode": "../../Wizard" } }
///
/// A walker (`mode` Walk) sets the body's sideways velocity and pulls it down by `gravity`; it goes up
/// ramps and stairs the region allows and around walls. A flier (`mode` Fly) heads for the region's
/// `flyHeight` and keeps it, over walls lower than that.
///
/// With `drivesBody` off it only says where to go: the body's script reads `desiredVelocity()` and moves
/// the body itself (to add knock-back, or to stop to attack).
///
/// When the target can't be reached it emits `noPath` and stops. When it hasn't moved for `stuckTime`
/// it finds a new path once; stuck again at the same place, it emits `noPath` and stops. Agents don't
/// steer around each other: they bump through physics.
class NavigationAgent3D : public Node
{
    DL_NODE(NavigationAgent3D, Node)

public:
    /// The region whose paths it follows. Empty: the scene's only `NavigationRegion3D`.
    NodeRef<NavigationRegion3D> region;
    /// Walk on the floor, or Fly at the region's `flyHeight`.
    NavigationMode3D mode = NavigationMode3D::Walk;
    /// Where to go, in world metres. Setting it (in the scene file or by code) sets the agent going.
    Vector3 target;
    /// A node to follow instead of `target`: it goes where that node is, all the time.
    NodeRef<Node3D> targetNode;
    /// How fast it moves, in metres per second.
    /// @range 0 20 0.1
    fx12 speed = 2;
    /// How close to the target counts as there, across the ground, in metres.
    /// @range 0 8 0.05
    fx12 stoppingDistance = 0.5;
    /// How many cells the target may move from where the path leads before it finds a new path.
    /// @range 0 16 1
    int replanDistance = 2;
    /// How long without moving counts as stuck, in seconds.
    /// @range 0.1 10 0.1
    fx12 stuckTime = 1;
    /// A walker's fall, in metres per second per second (fliers ignore it).
    /// @range 0 40 0.1
    fx12 gravity = 9.8;
    /// Whether it moves the body (sets `velocity`, calls `moveAndSlide()`); off, the body's script moves it.
    bool drivesBody = true;

    /// Emitted once on coming within `stoppingDistance` of the target.
    Signal<> reached;
    /// Emitted when the target can't be reached, or it got stuck twice at the same place; it stops.
    Signal<> noPath;

    /// Sets a position to go to (clears `targetNode`) and sets the agent going.
    void setTarget(Vector3 position);
    /// Stops: no target, no path, the body stands still (a walker still falls).
    void stop();
    /// Whether it is on its way (it has a target it hasn't reached).
    bool isMoving() const { return active_ && !arrived_; }
    /// The point it is heading for now (a corner of the path, or the target), in world metres.
    Vector3 nextPoint() const { return next_; }
    /// The velocity it wants, in metres per frame (as `CharacterBody3D::velocity`): toward `nextPoint()`
    /// at `speed` (a walker's across the ground only), or zero.
    Vector3 desiredVelocity() const { return desired_; }

protected:
    void engineExitTree() override;
    void engineProcess() override;

private:
    NavigationRegion3D *resolveRegion();
    void plan(NavigationRegion3D &r, Vector3 from, Vector3 to);
    void cancelRequest();
    void fail();
    void drive(CharacterBody3D &body);

    NavigationRequest request_;
    PathPoints path_;
    int pathIndex_ = 0;
    int plannedGoal_ = -1;     // the cell the current path leads to
    bool hasPath_ = false;
    bool active_ = false, arrived_ = false;
    Vector3 seenTarget_;       // `target` as last seen, to notice code writing it
    Vector3 next_, desired_;
    Vector3 checkpoint_;       // where it last made progress
    int stuckFrames_ = 0;
    bool replannedStuck_ = false;
    NavigationRegion3D *regionUsed_ = nullptr;
    NavigationMode3D modeUsed_ = NavigationMode3D::Walk; // the queue request_ went to
};
