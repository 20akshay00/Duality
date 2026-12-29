// Questions about points, segments, circles and polygons in the plane, for scripts (Godot's
// Geometry2D). The physics casts are elsewhere (point_cast.h, rounded_core.h).

#pragma once

#include "duality/core/math/linalg/vector2.h"

/// @page Geometry2D
/// Questions about points, lines and shapes in 2D that need no physics body: whether two lines cross,
/// or which point of a line is nearest.
///
///     #include "duality/core/math/geometry/geometry2d.h"
///
///     // A laser from the turret burns the player when it passes within 6 pixels:
///     if (geometry2d::segmentIntersectsCircle(muzzle, laserEnd, player->globalPosition(), 6))
///         player->burn();
///
/// All points must be in the same coordinates, such as global ones. For what is really in the level,
/// use a RayCast2D or the `PhysicsServer`'s queries, which know the bodies and their layers.

namespace geometry2d {

/// The point of the line from `a` to `b` that is nearest to `point`. It can be one of the ends.
Vector2 closestPointToSegment(Vector2 point, Vector2 a, Vector2 b);

/// Whether the line from `a` to `b` crosses or touches the line from `c` to `d`, and where: `crossing`
/// is set only if they do. Parallel lines never cross, even when they lie on each other.
bool segmentIntersectsSegment(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Vector2 &crossing);

/// Whether any part of the line from `a` to `b` is in a circle or touches it.
bool segmentIntersectsCircle(Vector2 a, Vector2 b, Vector2 centre, fx12 radius);

/// Whether `point` is in a circle or on its edge.
bool isPointInCircle(Vector2 point, Vector2 centre, fx12 radius);

/// Whether `point` is inside a polygon with any number of corners, dents included. The corners go
/// round in either direction. A point exactly on an edge may count as in or out.
///
///     const Vector2 pond[] = {{20, 40}, {90, 30}, {110, 80}, {40, 100}};
///     if (geometry2d::isPointInPolygon(position, {pond, 4})) ...
bool isPointInPolygon(Vector2 point, PointList corners);

} // namespace geometry2d
