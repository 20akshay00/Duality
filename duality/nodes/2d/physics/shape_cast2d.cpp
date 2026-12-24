#include "duality/nodes/2d/physics/shape_cast2d.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(ShapeCast2D,
        DL_FIELD(shape),
        DL_FIELD(radius),
        DL_FIELD(halfSize),
        DL_FIELD(height),
        DL_ACCESSOR(polygon, polygonPoints, setPolygonPoints),
        DL_FIELD(targetPosition),
        DL_FIELD(mask),
        DL_FIELD(enabled),
        DL_FIELD(collideWithBodies),
        DL_FIELD(collideWithAreas),
        DL_FIELD(excludeParent));

void ShapeCast2D::setPolygon(const Vector2 *points, int count)
{
    polygonCount_ = uint8_t(CollisionObject2D::storePolygon(*this, points, count, polygon_));
}

void ShapeCast2D::forceShapecastUpdate()
{
    DL_ASSERT(isInsideTree(), "'%s': a ShapeCast2D outside the tree", name());
    PhysicsServer &server = tree()->physics();
    step_ = server.step();
    const Transform2D t = transformUnder(parentTransform()); // where it is now
    const Vector2 to = t * targetPosition;
    hit_ = {};
    if (enabled && shape != CollisionShape::WorldBoundary && (shape != CollisionShape::Polygon || polygonCount_ > 0))
    {
        const CollisionObject2D *exclude = excludeParent && parent() ? parent()->as<CollisionObject2D>() : nullptr;
        hit_ = server.castShape(
            CollisionObject2D::worldShapeOf(*this, {shape, radius, halfSize, height, polygon_, polygonCount_, false}),
            shape, to - t.origin, mask, exclude, collideWithBodies, collideWithAreas);
    }
    if (!hit_)
    {
        hit_.t = 1;
        hit_.point = to;
    }
}

const PhysicsHit &ShapeCast2D::result()
{
    if (step_ != tree()->physics().step())
        forceShapecastUpdate();
    return hit_;
}

bool ShapeCast2D::isColliding() { return bool(result()); }
Node2D *ShapeCast2D::collider() { return result().collider; }
MapCell ShapeCast2D::colliderMapCell() { return result().mapCell; }
Vector2 ShapeCast2D::hitPosition() { return result().point; }
fx12 ShapeCast2D::hitFraction() { return result().t; }
Vector2 ShapeCast2D::collisionNormal() { return result().normal; }
