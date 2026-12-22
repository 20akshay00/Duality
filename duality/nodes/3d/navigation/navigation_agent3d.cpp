#include "duality/nodes/3d/navigation/navigation_agent3d.h"
#include "duality/nodes/tree/idle_frames.h"

DL_TYPE(NavigationAgent3D,
        DL_FIELD(region),
        DL_FIELD(mode),
        DL_FIELD(target),
        DL_FIELD(targetNode),
        DL_FIELD(speed),
        DL_FIELD(stoppingDistance),
        DL_FIELD(replanDistance),
        DL_FIELD(stuckTime),
        DL_FIELD(gravity),
        DL_FIELD(drivesBody),
        DL_SIGNAL(reached),
        DL_SIGNAL(noPath),
        DL_METHOD(stop));

namespace {
constexpr int FRAMES_PER_SECOND = 60; // velocities are per frame, as CharacterBody3D's
constexpr fx12 PROGRESS = 0.05;       // metres moved that count as progress (stuck detection)

Vector3 across(Vector3 v) { return {v.x, 0, v.z}; } // the part along the ground

int chebyshev(const NavigationHeightGrid &g, int a, int b)
{
    int dx = g.nodeX(a) - g.nodeX(b), dy = g.nodeY(a) - g.nodeY(b);
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    return dx > dy ? dx : dy;
}
} // namespace

void NavigationAgent3D::setTarget(Vector3 position)
{
    target = seenTarget_ = position;
    targetNode = NodeRef<Node3D>();
    active_ = true;
    arrived_ = false;
    replannedStuck_ = false;
    stuckFrames_ = 0;
}

void NavigationAgent3D::cancelRequest()
{
    if (regionUsed_)
        regionUsed_->cancel(request_, modeUsed_);
    request_.state = RequestState::Idle;
}

void NavigationAgent3D::stop()
{
    cancelRequest();
    active_ = arrived_ = hasPath_ = false;
    desired_ = {};
    targetNode = NodeRef<Node3D>();
    seenTarget_ = target;
}

void NavigationAgent3D::engineExitTree()
{
    cancelRequest();
    hasPath_ = false;
    regionUsed_ = nullptr;
}

NavigationRegion3D *NavigationAgent3D::resolveRegion()
{
    if (region)
        return region.get();
    if (!regionUsed_)
        regionUsed_ = NavigationRegion3D::only(tree());
    return regionUsed_;
}

void NavigationAgent3D::plan(NavigationRegion3D &r, Vector3 from, Vector3 to)
{
    if (request_.state == RequestState::Waiting)
    {
        if (modeUsed_ == mode)
            return; // its answer comes first; the target is checked again then
        cancelRequest(); // the mode changed: ask the other queue
    }
    regionUsed_ = &r;
    modeUsed_ = mode;
    r.request(request_, from, to, mode);
}

void NavigationAgent3D::fail()
{
    stop();
    noPath.emit();
}

void NavigationAgent3D::drive(CharacterBody3D &body)
{
    if (!drivesBody)
        return;
    if (mode == NavigationMode3D::Fly)
        body.velocity = desired_;
    else
    {
        // Across the ground from the path; up and down from gravity (pressed onto the floor while on it,
        // so moveAndSlide keeps to slopes and steps down).
        const fx12 fall = gravity / (FRAMES_PER_SECOND * FRAMES_PER_SECOND);
        body.velocity.x = desired_.x;
        body.velocity.z = desired_.z;
        body.velocity.y = body.isOnFloor() ? -fall : body.velocity.y - fall;
    }
    body.moveAndSlide();
}

void NavigationAgent3D::engineProcess()
{
    CharacterBody3D *body = parent() ? parent()->as<CharacterBody3D>() : nullptr;
    DL_ASSERT(body, "NavigationAgent3D '%s' must be a child of a CharacterBody3D", name());
    if (!(target == seenTarget_)) // code wrote `target`
        setTarget(target);
    if (targetNode && !active_)
        active_ = true;
    desired_ = {};
    if (!active_)
    {
        drive(*body);
        return;
    }
    NavigationRegion3D *r = resolveRegion();
    DL_ASSERT(r, "NavigationAgent3D '%s': no NavigationRegion3D in the scene", name());
    if (!r->hasGrid())
        return;

    const Vector3 at = body->globalPosition();
    const Vector3 goal = targetNode ? targetNode->globalPosition() : target;
    next_ = goal;
    const fx12 distance = across(goal - at).length();
    const fx12 half = r->cellSize / 2;

    // There: stand until the target moves half a cell further away than the stopping distance.
    if (distance <= stoppingDistance || (arrived_ && distance <= stoppingDistance + half))
    {
        if (!arrived_)
        {
            arrived_ = true;
            hasPath_ = false;
            cancelRequest();
            drive(*body);
            reached.emit();
            return;
        }
        drive(*body);
        return;
    }
    arrived_ = false;
    idle_frames::requestFrame(); // on its way: the body moves every frame

    if (request_.state == RequestState::Found)
    {
        path_ = request_.points;
        plannedGoal_ = request_.goal;
        pathIndex_ = 0;
        hasPath_ = modeUsed_ == mode; // a path for the other way of moving is no use
        request_.state = RequestState::Idle;
    }
    else if (request_.state == RequestState::NoPath)
    {
        request_.state = RequestState::Idle;
        fail();
        return;
    }

    const NavigationHeightGrid &grid = r->grid(mode);
    if (!hasPath_ || chebyshev(grid, r->cellAt(goal), plannedGoal_) > replanDistance)
        plan(*r, at, goal);

    if (hasPath_)
    {
        // A corner counts as passed within an eighth of a cell across the ground: half a cell would let
        // the body cut the corner and come to rest on the wall's edge.
        const fx12 reach = r->cellSize / 8;
        while (pathIndex_ < path_.count &&
               across(r->cellCentre(path_.nodes[pathIndex_], mode) - at).length() <= reach)
            ++pathIndex_;
        if (pathIndex_ < path_.count)
            next_ = r->cellCentre(path_.nodes[pathIndex_], mode);
        else if (path_.truncated)
        {
            hasPath_ = false; // the end of a long path's first part: find the rest
            plan(*r, at, goal);
        }
        if (mode == NavigationMode3D::Fly)
            next_.y = r->origin().y + r->flyHeight; // the target too: fliers keep their height
        const Vector3 toward = mode == NavigationMode3D::Fly ? next_ - at : across(next_ - at);
        if (hasPath_ && toward.lengthSquared() > 0)
            desired_ = toward.normalized() * (speed / FRAMES_PER_SECOND);
    }
    drive(*body);

    // Stuck: wanting to move but not getting PROGRESS metres for stuckTime (a walker's across the
    // ground: falling in place is no progress; a flier's climbing counts).
    const Vector3 travelled = at - checkpoint_;
    const bool moved = (mode == NavigationMode3D::Fly ? travelled : across(travelled)).length() > PROGRESS;
    if (moved)
        replannedStuck_ = false; // somewhere new: a later stuck is a new place
    if (moved || desired_.lengthSquared() == 0)
    {
        checkpoint_ = at;
        stuckFrames_ = 0;
        return;
    }
    if (++stuckFrames_ < (stuckTime * FRAMES_PER_SECOND).toInt())
        return;
    stuckFrames_ = 0;
    if (replannedStuck_)
    {
        fail();
        return;
    }
    replannedStuck_ = true;
    hasPath_ = false;
    plan(*r, at, goal);
}
