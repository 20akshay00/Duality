#include "duality/nodes/3d/paths/path_follow3d.h"

#include "duality/core/math/linalg/basis.h"
#include "duality/nodes/3d/paths/path3d.h"

DL_TYPE(PathFollow3D,
        DL_FIELD(progress),
        DL_FIELD(loop),
        DL_FIELD(rotates),
        DL_FIELD(up));

namespace {

const Path3D *pathOf(const Node &node) { return node.parent() ? node.parent()->as<Path3D>() : nullptr; }

// Below this, forward and up count as parallel (|forward x up|^2, both of length 1): about 1 degree.
constexpr fx12 PARALLEL = fx12::fromRaw(2);

} // namespace

fx12 PathFollow3D::pathLength() const
{
    const Path3D *path = pathOf(*this);
    return path ? path->length() : fx12(0);
}

fx12 PathFollow3D::progressRatio() const
{
    const fx12 length = pathLength();
    return length > 0 ? progress / length : fx12(0);
}

void PathFollow3D::setProgressRatio(fx12 ratio) { progress = ratio * pathLength(); }

InheritedState PathFollow3D::propagate(InheritedState fromParent)
{
    if (const Path3D *path = pathOf(*this))
    {
        const Path3D::Curve &curve = path->curve();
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
            const Vector3 forward = curve.directionAt(progress).normalized();
            const Vector3 lean = up.normalized();
            if (forward != Vector3::ZERO && lean != Vector3::ZERO && forward.cross(lean).lengthSquared() > PARALLEL)
                rotation = Basis::lookingAt(forward, lean).getEuler();
        }
    }
    return Node3D::propagate(fromParent);
}
