#include "duality/nodes/2d/area2d.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar.h"
#include "duality/core/math/sweep.h"
#include "duality/nodes/tree/physics_server.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>
#include <cstdint>

DL_TYPE(CollisionObject2D,
        DL_FIELD(shape),
        DL_FIELD(radius),
        DL_FIELD(halfSize),
        DL_FIELD(layer),
        DL_FIELD(mask));

DL_TYPE(Area2D, DL_SIGNAL(areaEntered), DL_SIGNAL(areaExited), DL_SIGNAL(bodyEntered), DL_SIGNAL(bodyExited));

// --- Shapes -----------------------------------------------------------------------------

CollisionObject2D::WorldShape CollisionObject2D::computeWorldShape() const
{
    // Scale: this node's and its Node2D ancestors' (rotation is ignored).
    Vector2 s = scale;
    for (const Node *n = parent(); n; n = n->parent())
        if (const Node2D *n2 = n->as<Node2D>())
            s = {s.x * n2->scale.x, s.y * n2->scale.y};
    s = {abs(s.x), abs(s.y)};

    WorldShape w;
    w.centre = parentTransform() * position; // (= globalPosition() after propagate())
    w.radius = radius * std::max(s.x, s.y);
    w.half = {halfSize.x * s.x, halfSize.y * s.y};
    if (shape == CollisionShape::WorldBoundary) // the one shape rotation turns
        w.normal = (parentTransform() * localTransform()).applyBasis({0, -1}).normalized();
    return w;
}

// Touching edges don't count as overlapping (strict comparisons). Squares and sums
// of squares in 64 bits: a distance of 300 px is 300 * 4096 in fx12, and its square
// (24 fraction bits) needs about 41 bits.
fx12 CollisionObject2D::extentAlong(const WorldShape &w, CollisionShape kind, Vector2 n)
{
    if (kind == CollisionShape::Circle)
        return w.radius;
    if (kind == CollisionShape::Rect)
        return abs(n.x) * w.half.x + abs(n.y) * w.half.y;
    return 0;
}

bool CollisionObject2D::test(const WorldShape &a, CollisionShape shapeA, const WorldShape &b, CollisionShape shapeB)
{
    // A world boundary: is the other shape across the line?
    if (shapeA == CollisionShape::WorldBoundary || shapeB == CollisionShape::WorldBoundary)
    {
        if (shapeA == shapeB)
            return false; // two boundaries never collide (as in Godot)
        const WorldShape &line = shapeA == CollisionShape::WorldBoundary ? a : b;
        const WorldShape &other = shapeA == CollisionShape::WorldBoundary ? b : a;
        const CollisionShape kind = shapeA == CollisionShape::WorldBoundary ? shapeB : shapeA;
        return halfPlaneGap(other.centre, extentAlong(other, kind, line.normal), {line.centre, line.normal}) < 0;
    }

    int64_t dx = int64_t(a.centre.x.raw()) - b.centre.x.raw();
    int64_t dy = int64_t(a.centre.y.raw()) - b.centre.y.raw();

    if (shapeA == CollisionShape::Circle && shapeB == CollisionShape::Circle)
        return squared(dx) + squared(dy) < squared(int64_t(a.radius.raw()) + b.radius.raw());

    if (shapeA == CollisionShape::Rect && shapeB == CollisionShape::Rect)
        return (dx < 0 ? -dx : dx) < int64_t(a.half.x.raw()) + b.half.x.raw() &&
               (dy < 0 ? -dy : dy) < int64_t(a.half.y.raw()) + b.half.y.raw();

    // Circle and rectangle: the rectangle's point nearest the circle's centre.
    const WorldShape &c = shapeA == CollisionShape::Circle ? a : b;
    const WorldShape &r = shapeA == CollisionShape::Circle ? b : a;
    int64_t cx = c.centre.x.raw(), cy = c.centre.y.raw();
    int64_t px = std::clamp(cx, int64_t(r.centre.x.raw()) - r.half.x.raw(), int64_t(r.centre.x.raw()) + r.half.x.raw());
    int64_t py = std::clamp(cy, int64_t(r.centre.y.raw()) - r.half.y.raw(), int64_t(r.centre.y.raw()) + r.half.y.raw());
    return squared(cx - px) + squared(cy - py) < squared(int64_t(c.radius.raw()));
}

bool CollisionObject2D::overlaps(const CollisionObject2D &other) const
{
    return test(computeWorldShape(), shape, other.computeWorldShape(), other.shape);
}

CollisionObject2D::~CollisionObject2D()
{
    if (registeredIn_)
        registeredIn_->remove(*this, false);
}

void CollisionObject2D::engineEnterTree()
{
    Node2D::engineEnterTree();
    tree()->physics().add(*this);
}

void CollisionObject2D::engineExitTree()
{
    if (registeredIn_)
        registeredIn_->remove(*this);
    Node2D::engineExitTree();
}
