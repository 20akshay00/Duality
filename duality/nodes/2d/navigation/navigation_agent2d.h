// NavigationAgent2D: steers its parent CharacterBody2D along paths a NavigationRegion2D finds
// (G12a, docs/engine-gaps-plan.md). It searches again only when the target has moved more than
// `replanDistance` cells from the last search's goal, or when it makes no progress for
// `stuckTime`: an agent chasing a target that stands still costs no searches.

#pragma once

#include "duality/nodes/2d/navigation/navigation_region2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/signal.h"

/// Walks its parent `CharacterBody2D` to a target around the walls of a `NavigationRegion2D`'s tile map.
///
/// The node for enemies that chase or patrol: give it a `target` position, or a `targetNode` to follow,
/// and it finds a path, moves the body along it with `moveAndSlide()` at `speed`, and emits `reached`
/// within `stoppingDistance` of the target. When the target moves more than `replanDistance` tiles from
/// where the path led, it finds a new one.
///
///     { "name": "Agent", "type": "NavigationAgent2D", "props": { "targetNode": "../../Player" } }
///
///     agent->setTarget(door->globalPosition());   // or from code, a position
///
/// With `drivesBody` off it only says where to go: the body's script reads `desiredVelocity()` and moves
/// the body itself (to add knock-back, or to stop to attack).
///
/// When the target can't be reached it emits `noPath` and stops. When it hasn't moved for `stuckTime`
/// (pushed against another body, say) it finds a new path once; stuck again at the same place, it emits
/// `noPath` and stops. Agents don't steer around each other: they bump through physics.
///
/// On a map that changes (`TileMapLayer`, `changeableCells`), a new wall across its way makes it find another
/// path. After `noPath` for a target walled off, it sets out again by itself when a wall opens and the target
/// can be reached; `stop()` ends that wait, and so does another target.
class NavigationAgent2D : public Node
{
    DL_NODE(NavigationAgent2D, Node)

public:
    /// The region whose paths it walks. Empty: the scene's only `NavigationRegion2D`.
    NodeRef<NavigationRegion2D> region;
    /// Where to go, in world pixels. Setting it (in the scene file or by code) sets the agent going.
    Vector2 target;
    /// A node to follow instead of `target`: it goes where that node is, all the time.
    NodeRef<Node2D> targetNode;
    /// How fast it walks, in pixels per second.
    /// @range 0 600 1
    fx12 speed = 60;
    /// How close to the target counts as there, in pixels.
    /// @range 0 64 0.5
    fx12 stoppingDistance = 4;
    /// How many tiles the target may move from where the path leads before it finds a new path.
    /// @range 0 16 1
    int replanDistance = 2;
    /// How long without moving counts as stuck, in seconds.
    /// @range 0.1 10 0.1
    fx12 stuckTime = 1;
    /// Whether it moves the body (sets `velocity`, calls `moveAndSlide()`); off, the body's script moves it.
    bool drivesBody = true;

    /// Emitted once on coming within `stoppingDistance` of the target.
    Signal<> reached;
    /// Emitted when the target can't be reached, or it got stuck twice at the same place; it stops.
    Signal<> noPath;

    /// Sets a position to go to (clears `targetNode`) and sets the agent going.
    void setTarget(Vector2 position);
    /// Stops: no target, no path, the body stands still.
    void stop();
    /// Whether it is on its way (it has a target it hasn't reached).
    bool isMoving() const { return active_ && !arrived_; }
    /// The point it is walking to now (a corner of the path, or the target), in world pixels.
    Vector2 nextPoint() const { return next_; }
    /// The velocity it wants, in pixels per frame (as `CharacterBody2D::velocity`): toward `nextPoint()`
    /// at `speed`, or zero.
    Vector2 desiredVelocity() const { return desired_; }

protected:
    void engineExitTree() override;
    void engineProcess() override;

private:
    NavigationRegion2D *resolveRegion();
    void plan(NavigationRegion2D &r, Vector2 from, Vector2 to);
    void fail();
    // The map changed under the path: whether a wall now crosses what is left of it.
    bool pathBlocked(const NavigationRegion2D &r, Vector2 at) const;
    // Walled off, and a wall opened since: sets out again.
    void retryWhenOpened();
    void drive(CharacterBody2D &body);

    NavigationRequest request_;
    PathPoints path_;
    int pathIndex_ = 0;
    int plannedGoal_ = -1;     // the cell the current path leads to
    bool hasPath_ = false;
    bool active_ = false, arrived_ = false;
    Vector2 seenTarget_;       // `target` as last seen, to notice code writing it
    Vector2 next_, desired_;
    Vector2 checkpoint_;       // where it last made progress
    int stuckFrames_ = 0;
    bool replannedStuck_ = false;
    NavigationRegion2D *regionUsed_ = nullptr;

    // The region's counts (NavigationRegion2D::wallsAdded and the others) that the path is good for, and
    // those when the request was made.
    uint32_t pathWalls_ = 0, requestWalls_ = 0, requestOpenings_ = 0, pathGrid_ = 0;
    bool walledOff_ = false; // stopped because no path leads there: waiting for a wall to open
    bool retrying_ = false;  // set out from that wait: finding no path again isn't told again
    Vector2 walledTarget_;
    NodeRef<Node2D> walledNode_;
};
