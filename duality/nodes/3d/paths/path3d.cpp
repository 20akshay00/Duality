#include "duality/nodes/3d/paths/path3d.h"

#include "duality/core/assert.h"

DL_TYPE(Path3D,
        DL_FIELD(closed),
        DL_FIELD(bakeInterval),
        DL_ACCESSOR(points, points, setPoints),
        DL_ACCESSOR(inHandles, inHandles, setInHandles),
        DL_ACCESSOR(outHandles, outHandles, setOutHandles));

namespace {

// Copies up to `limit` points from `list` into `to`, zeroing the rest.
void copyPoints(Vector3 *to, Point3List list, int limit)
{
    for (int i = 0; i < limit; i++)
        to[i] = i < list.count ? list.points[i] : Vector3{};
}

} // namespace

void Path3D::setPoints(Point3List list)
{
    DL_ASSERT(list.count >= 0 && list.count <= MAX_POINTS, "'%s': a path of %d points (at most %d)", name(), list.count,
              MAX_POINTS);
    copyPoints(points_, list, MAX_POINTS);
    count_ = list.count;
    dirty_ = true;
}

void Path3D::setInHandles(Point3List list)
{
    copyPoints(inHandles_, list, MAX_POINTS);
    dirty_ = true;
}

void Path3D::setOutHandles(Point3List list)
{
    copyPoints(outHandles_, list, MAX_POINTS);
    dirty_ = true;
}

void Path3D::addPoint(Vector3 position, Vector3 inHandle, Vector3 outHandle)
{
    DL_ASSERT(count_ < MAX_POINTS, "'%s': a path holds at most %d points", name(), MAX_POINTS);
    points_[count_] = position;
    inHandles_[count_] = inHandle;
    outHandles_[count_] = outHandle;
    count_++;
    dirty_ = true;
}

void Path3D::clearPoints()
{
    count_ = 0;
    dirty_ = true;
}

const Path3D::Curve &Path3D::curve() const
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

void Path3D::engineEnterTree()
{
    curve(); // sample while the scene loads, not on the first frame a follower moves
}
