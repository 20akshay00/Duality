// Questions about points, segments, spheres and planes in space, for scripts (Godot's Geometry3D).

#pragma once

#include "duality/core/math/geometry/plane.h"
#include "duality/core/math/linalg/vector3.h"

/// @page Geometry3D
/// Questions about points, lines and planes in 3D that need no physics body.
///
///     #include "duality/core/math/geometry/geometry3d.h"
///
///     // Where the stylus points on the ground, at height 0:
///     const Plane ground = Plane::fromNormalAndPoint(Vector3::UP, Vector3::ZERO);
///     Vector3 spot;
///     if (geometry3d::rayIntersectsPlane(camera->projectRayOrigin(touch), camera->projectRayNormal(touch), ground, spot))
///         marker->position = spot;
///
/// All points must be in the same coordinates, such as global ones. For what is really in the level,
/// use a RayCast3D or the `PhysicsServer3D`'s queries, which know the bodies and their layers.

namespace geometry3d {

/// The point of the line from `a` to `b` that is nearest to `point`. It can be one of the ends.
Vector3 closestPointToSegment(Vector3 point, Vector3 a, Vector3 b);

/// The two points where the lines from `a` to `b` and from `c` to `d` are nearest each other: `onFirst`
/// is on the first line, `onSecond` on the second.
void closestPointsBetweenSegments(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 &onFirst, Vector3 &onSecond);

/// Whether any part of the line from `a` to `b` is in a sphere or touches it.
bool segmentIntersectsSphere(Vector3 a, Vector3 b, Vector3 centre, fx12 radius);

/// Whether a line that starts at `origin` and goes on for ever along `direction` meets a plane, from
/// either side, and where: `hit` is set only if it does.
///
/// `direction` can have any length but 0. A line almost along the plane, which would meet it more than
/// 100000 metres away, counts as missing it.
bool rayIntersectsPlane(Vector3 origin, Vector3 direction, const Plane &plane, Vector3 &hit);

} // namespace geometry3d
