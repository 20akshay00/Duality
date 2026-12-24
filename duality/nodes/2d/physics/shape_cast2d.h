// ShapeCast2D: a shape swept from the node to targetPosition, asking the PhysicsServer what it touches
// first (Godot's ShapeCast2D, which lists every contact; this one reports the nearest). RayCast2D
// (ray_cast2d.h) with a width: the same settings, and the same answer kept for a frame.
// site/internals/physics.md.

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/servers/physics_server.h"

/// A shape moved from the node to targetPosition, reporting the first thing it touches.
///
/// Use it where a `RayCast2D` is too thin: a wide beam, the ground under both of an enemy's feet, whether a
/// body would fit through a gap ahead. A ray down from the middle of a wide enemy misses the ledge under its
/// front foot; a box as wide as the enemy doesn't.
///
/// The shape is centred on the node and turns and scales with it, as a collision object's does: a circle,
/// a rectangle, a capsule, or a convex polygon. `targetPosition` is in the node's own space. It touches bodies
/// and solid tiles by default, and areas and tiles marked `area` with `collideWithAreas`; `mask` picks the
/// layers.
///
///     if (beam->isColliding())
///         spark->position = beam->hitPosition();   // where the beam stops
///
/// Something the shape already overlaps where it starts counts only if the cast goes further into it, as for
/// a moving body: a cast along the floor it rests on doesn't hit that floor.
///
/// The answer is worked out the first time it is read in a frame and kept for the rest of that frame.
/// After moving the node or changing its settings within the frame, `forceShapecastUpdate()` casts again. A
/// cast looks at every collision object in the scene and at the tiles its path covers, so a wide one over
/// small tiles costs more than a ray. It must be under 512 pixels long.
class ShapeCast2D : public Node2D
{
    DL_NODE(ShapeCast2D, Node2D)

public:
    /// The shape's kind: Circle, Rect, Capsule or Polygon. A WorldBoundary can't be moved, so it hits nothing.
    /// @group Shape
    CollisionShape shape = CollisionShape::Circle;
    /// A circle's or capsule's radius, in pixels.
    /// @range 0 128 0.5
    /// @group Shape
    /// @showIf shape Circle Capsule
    fx12 radius = 8;
    /// A rectangle's half width and half height, in pixels.
    /// @group Shape
    /// @showIf shape Rect
    Vector2 halfSize{8, 8};
    /// A capsule's height from end to end, in pixels.
    /// @range 0 256 0.5
    /// @group Shape
    /// @showIf shape Capsule
    fx12 height = 32;
    /// Where the shape's centre ends, in the node's space, in pixels.
    Vector2 targetPosition{0, 50};
    /// The physics layers it hits (bits).
    /// @flags layers
    int mask = 1;
    /// Whether it looks for hits.
    bool enabled = true;
    /// What it hits: bodies (and solid tiles), areas (and tiles marked `area`), or both.
    bool collideWithBodies = true, collideWithAreas = false;
    /// Ignore the collision object it is a child of (an enemy's cast doesn't touch the enemy).
    bool excludeParent = true;

    /// Sets a Polygon shape's points, in the node's space, in pixels: convex, in either order, at most 8.
    ///
    /// Stops with an error if they aren't convex or there are more than 8. 0 points: no polygon.
    void setPolygon(const Vector2 *points, int count);
    int polygonCount() const { return polygonCount_; }
    const Vector2 *polygon() const { return polygon_; }
    /// A Polygon's points, in the node's space: convex, in either order, at most 8.
    /// @group Shape
    /// @showIf shape Polygon
    PointList polygonPoints() const { return {polygon_, polygonCount_}; }
    void setPolygonPoints(PointList points) { setPolygon(points.points, points.count); }

    /// Whether the shape touches something on its way this frame.
    ///
    /// Worked out when first asked in a frame and kept for the rest of it; the node must be in the tree.
    bool isColliding();
    /// The first thing it touches: a CollisionObject2D or a TileMapLayer; null if nothing.
    Node2D *collider();
    /// The cell of the tile it touches, when collider() is a TileMapLayer.
    MapCell colliderMapCell();
    /// Where the shape's centre is when it touches, in world pixels; the end of the cast if it touches
    /// nothing. For a circle, the point touched is `radius` from there against collisionNormal().
    Vector2 hitPosition();
    /// How much of the way it goes before touching something, from 0 to 1; 1 if it touches nothing.
    fx12 hitFraction();
    /// The direction (length 1) the touched surface faces, against the cast.
    Vector2 collisionNormal();
    /// Casts again now, from where the node is: after moving it or changing its settings within the
    /// frame.
    void forceShapecastUpdate();

private:
    const PhysicsHit &result();
    Vector2 polygon_[MAX_POLYGON_POINTS];
    uint8_t polygonCount_ = 0;
    PhysicsHit hit_; // without a collider: t = 1 and the end of the cast
    uint32_t step_ = UINT32_MAX; // the server's frame when hit_ was found
};
