#include "duality/nodes/2d/paths/path_follow2d.h"

#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/paths/path2d.h"

DL_TYPE(PathFollow2D,
        DL_FIELD(progress),
        DL_FIELD(loop),
        DL_FIELD(rotates));

namespace {

const Path2D *pathOf(const Node &node) { return node.parent() ? node.parent()->as<Path2D>() : nullptr; }

} // namespace

fx12 PathFollow2D::pathLength() const
{
    const Path2D *path = pathOf(*this);
    return path ? path->length() : fx12(0);
}

fx12 PathFollow2D::progressRatio() const
{
    const fx12 length = pathLength();
    return length > 0 ? progress / length : fx12(0);
}

void PathFollow2D::setProgressRatio(fx12 ratio) { progress = ratio * pathLength(); }

InheritedState PathFollow2D::propagate(InheritedState fromParent)
{
    if (const Path2D *path = pathOf(*this))
    {
        const Path2D::Curve &curve = path->curve();
        const fx12 length = curve.length();
        if (length > 0)
        {
            if (loop)
            {
                // Kept wrapped, so a script adding to progress forever never overflows.
                int32_t raw = progress.raw() % length.raw();
                if (raw < 0)
                    raw += length.raw();
                progress = fx12::fromRaw(raw);
            }
            else
                progress = progress < 0 ? fx12(0) : progress > length ? length : progress;
        }
        position = curve.positionAt(progress);
        if (rotates && curve.count() >= 2)
        {
            const Vector2 d = curve.directionAt(progress);
            rotation = atan2Fx(d.y, d.x);
        }
    }
    return Node2D::propagate(fromParent);
}
