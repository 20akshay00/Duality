#include "duality/nodes/2d/navigation/navigation_agent2d.h"
#include "duality/nodes/tree/idle_frames.h"

DL_TYPE(NavigationAgent2D,
        DL_FIELD(region),
        DL_FIELD(target),
        DL_FIELD(targetNode),
        DL_FIELD(speed),
        DL_FIELD(stoppingDistance),
        DL_FIELD(replanDistance),
        DL_FIELD(stuckTime),
        DL_FIELD(drivesBody),
        DL_SIGNAL(reached),
        DL_SIGNAL(noPath),
        DL_METHOD(stop));

namespace {
constexpr int FRAMES_PER_SECOND = 60; // velocities are per frame, as CharacterBody2D's
constexpr fx12 PROGRESS = 2;          // pixels moved that count as progress (stuck detection)

int chebyshev(const NavigationGrid &g, int a, int b)
{
    int dx = g.nodeX(a) - g.nodeX(b), dy = g.nodeY(a) - g.nodeY(b);
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    return dx > dy ? dx : dy;
}
} // namespace

void NavigationAgent2D::setTarget(Vector2 position)
{
    target = seenTarget_ = position;
    targetNode = NodeRef<Node2D>();
    active_ = true;
    arrived_ = false;
    replannedStuck_ = false;
    walledOff_ = retrying_ = false;
    stuckFrames_ = 0;
}

void NavigationAgent2D::stop()
{
    if (regionUsed_)
        regionUsed_->cancel(request_);
    request_.state = RequestState::Idle;
    active_ = arrived_ = hasPath_ = false;
    walledOff_ = retrying_ = false;
    desired_ = {};
    targetNode = NodeRef<Node2D>();
    seenTarget_ = target;
}

void NavigationAgent2D::engineExitTree()
{
    if (regionUsed_)
        regionUsed_->cancel(request_);
    request_.state = RequestState::Idle;
    hasPath_ = false;
    regionUsed_ = nullptr;
}

NavigationRegion2D *NavigationAgent2D::resolveRegion()
{
    if (region)
        return region.get();
    if (!regionUsed_)
        regionUsed_ = NavigationRegion2D::only(tree());
    return regionUsed_;
}

void NavigationAgent2D::plan(NavigationRegion2D &r, Vector2 from, Vector2 to)
{
    if (request_.state == RequestState::Waiting)
        return; // its answer comes first; the target is checked again then
    regionUsed_ = &r;
    r.request(request_, from, to);
    requestWalls_ = r.wallsAdded();
    requestOpenings_ = r.wallsOpened();
}

bool NavigationAgent2D::pathBlocked(const NavigationRegion2D &r, Vector2 at) const
{
    int from = r.cellAt(at), visited = 0;
    for (int i = pathIndex_; i < path_.count; ++i)
    {
        if (!r.grid().lineOpen(from, path_.nodes[i], visited))
            return true;
        from = path_.nodes[i];
    }
    return false;
}

void NavigationAgent2D::retryWhenOpened()
{
    if (!walledOff_ || !regionUsed_ || !regionUsed_->hasGrid() || regionUsed_->wallsOpened() == requestOpenings_)
        return;
    const NodeRef<Node2D> node = walledNode_;
    setTarget(walledTarget_);
    targetNode = node;
    retrying_ = true;
}

void NavigationAgent2D::fail()
{
    stop();
    noPath.emit();
}

void NavigationAgent2D::drive(CharacterBody2D &body)
{
    if (!drivesBody)
        return;
    body.velocity = desired_;
    body.moveAndSlide();
}

void NavigationAgent2D::engineProcess()
{
    CharacterBody2D *body = parent() ? parent()->as<CharacterBody2D>() : nullptr;
    DL_ASSERT(body, "NavigationAgent2D '%s' must be a child of a CharacterBody2D", name());
    if (!(target == seenTarget_)) // code wrote `target`
        setTarget(target);
    if (targetNode && !active_)
    {
        active_ = true;
        walledOff_ = retrying_ = false;
    }
    if (!active_)
        retryWhenOpened();
    desired_ = {};
    if (!active_)
        return;
    NavigationRegion2D *r = resolveRegion();
    DL_ASSERT(r, "NavigationAgent2D '%s': no NavigationRegion2D in the scene", name());
    if (!r->hasGrid())
        return;

    const Vector2 at = body->globalPosition();
    const Vector2 goal = targetNode ? targetNode->globalPosition() : target;
    next_ = goal;
    const fx12 distance = (goal - at).length();
    const fx12 half = fx12(r->cellSize()) / 2;

    // There: stand until the target moves half a cell further away than the stopping distance.
    if (distance <= stoppingDistance || (arrived_ && distance <= stoppingDistance + half))
    {
        if (!arrived_)
        {
            arrived_ = true;
            hasPath_ = false;
            r->cancel(request_);
            request_.state = RequestState::Idle;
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
        hasPath_ = true;
        retrying_ = false;
        pathWalls_ = requestWalls_;
        pathGrid_ = r->gridsBuilt();
        request_.state = RequestState::Idle;
    }
    else if (request_.state == RequestState::NoPath)
    {
        const bool told = retrying_;
        const Vector2 wanted = target;
        const NodeRef<Node2D> node = targetNode;
        stop();
        walledOff_ = true;
        walledTarget_ = wanted;
        walledNode_ = node;
        if (!told)
            noPath.emit(); // a handler may set another target, which ends the wait
        return;
    }
    if (hasPath_ && pathGrid_ != r->gridsBuilt())
        hasPath_ = false; // its cells were another map's
    if (hasPath_ && pathWalls_ != r->wallsAdded())
    {
        pathWalls_ = r->wallsAdded();
        hasPath_ = !pathBlocked(*r, at);
    }

    const NavigationGrid &grid = r->grid();
    if (!hasPath_ || chebyshev(grid, r->cellAt(goal), plannedGoal_) > replanDistance)
        plan(*r, at, goal);

    if (hasPath_)
    {
        // A corner counts as passed within an eighth of a cell: half a cell would let the body cut
        // the corner and come to rest on the wall's edge, short of the next straight run.
        const fx12 reach = fx12(r->cellSize()) / 8;
        while (pathIndex_ < path_.count && (r->cellCentre(path_.nodes[pathIndex_]) - at).length() <= reach)
            ++pathIndex_;
        if (pathIndex_ < path_.count)
            next_ = r->cellCentre(path_.nodes[pathIndex_]);
        else if (path_.truncated)
        {
            hasPath_ = false; // the end of a long path's first part: find the rest
            plan(*r, at, goal);
        }
        const Vector2 toward = next_ - at;
        if (hasPath_ && toward.lengthSquared() > 0)
            desired_ = toward.normalized() * (speed / FRAMES_PER_SECOND);
    }
    drive(*body);

    // Stuck: wanting to move but not getting PROGRESS pixels from the checkpoint for stuckTime.
    const bool moved = (at - checkpoint_).length() > PROGRESS;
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
