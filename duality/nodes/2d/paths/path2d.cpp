#include "duality/nodes/2d/paths/path2d.h"

#include "duality/core/assert.h"

DL_TYPE(Path2D,
        DL_FIELD(closed),
        DL_FIELD(bakeInterval),
        DL_ACCESSOR(points, points, setPoints),
        DL_ACCESSOR(inHandles, inHandles, setInHandles),
        DL_ACCESSOR(outHandles, outHandles, setOutHandles));

namespace {

// Copies up to `limit` points from `list` into `to`, zeroing the rest.
void copyPoints(Vector2 *to, PointList list, int limit)
{
    for (int i = 0; i < limit; i++)
        to[i] = i < list.count ? list.points[i] : Vector2{};
}

} // namespace

void Path2D::setPoints(PointList list)
{
    DL_ASSERT(list.count >= 0 && list.count <= MAX_POINTS, "'%s': a path of %d points (at most %d)", name(), list.count,
              MAX_POINTS);
    copyPoints(points_, list, MAX_POINTS);
    count_ = list.count;
    dirty_ = true;
}

void Path2D::setInHandles(PointList list)
{
    copyPoints(inHandles_, list, MAX_POINTS);
    dirty_ = true;
}

void Path2D::setOutHandles(PointList list)
{
    copyPoints(outHandles_, list, MAX_POINTS);
    dirty_ = true;
}

void Path2D::addPoint(Vector2 position, Vector2 inHandle, Vector2 outHandle)
{
    DL_ASSERT(count_ < MAX_POINTS, "'%s': a path holds at most %d points", name(), MAX_POINTS);
    points_[count_] = position;
    inHandles_[count_] = inHandle;
    outHandles_[count_] = outHandle;
    count_++;
    dirty_ = true;
}

void Path2D::clearPoints()
{
    count_ = 0;
    dirty_ = true;
}

const Path2D::Curve &Path2D::curve() const
{
    if (dirty_ || sampledInterval_ != bakeInterval || sampledClosed_ != closed)
    {
        curve_.sample(points_, inHandles_, outHandles_, count_, bakeInterval, closed);
        sampledInterval_ = bakeInterval;
        sampledClosed_ = closed;
        dirty_ = false;
    }
    return curve_;
}

void Path2D::engineEnterTree()
{
    curve(); // sample while the scene loads, not on the first frame a follower moves
}
