#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // push-out's transforms: 64-bit products

#include "duality/nodes/3d/physics/collision_object3d.h"

#include "duality/core/assert.h"
#include "duality/nodes/servers/physics_server3d.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

DL_TYPE(CollisionObject3D,
        DL_FIELD(shape),
        DL_FIELD(collisionMesh),
        DL_FIELD(radius),
        DL_FIELD(halfSize),
        DL_FIELD(height),
        DL_FIELD(layer),
        DL_FIELD(mask));

// --- Shapes -----------------------------------------------------------------------------

CollisionObject3D::WorldShape CollisionObject3D::computeWorldShape() const
{
    // Unmoved since propagate: the global transform is already the product.
    const Transform3D global = movedSincePropagate() ? parentTransform() * localTransform() : globalTransform();
    const Basis &b = global.basis;
    WorldShape w;
    w.centre = global.origin;
    w.up = b.y.normalized();
    switch (shape)
    {
    case CollisionShape3D::Sphere:
        w.radius = radius * std::max({b.x.length(), b.y.length(), b.z.length()});
        w.corners[0] = w.centre;
        w.cornerCount = 1;
        break;
    case CollisionShape3D::Capsule:
    {
        // Round across the axis, by the larger of the two scales across it; the ends' centres
        // along it, height / 2 - radius from the centre.
        w.radius = radius * std::max(b.x.length(), b.z.length());
        const fx12 reach = std::max(fx12(0), height / 2 * b.y.length() - w.radius);
        w.halfAxis = w.up * reach;
        w.corners[0] = w.centre - w.halfAxis;
        w.corners[1] = w.centre + w.halfAxis;
        w.cornerCount = 2;
        w.topology = &SEGMENT_TOPOLOGY;
        break;
    }
    case CollisionShape3D::Box:
        boxCorners(w.centre, b.x * halfSize.x, b.y * halfSize.y, b.z * halfSize.z, w.corners);
        coreNormals(w.corners, BOX_TOPOLOGY, w.centre, w.normals);
        w.cornerCount = 8;
        w.topology = &BOX_TOPOLOGY;
        break;
    case CollisionShape3D::WorldBoundary:
        break;
    case CollisionShape3D::Mesh:
    {
        // Its world bounds as two corners about their middle (boundsHalf reads them); radius 0.
        w.mesh = collisionMesh;
        w.place = global;
        {
            // Push-out works in the mesh's metres, with the radius scaled once: only for an even scale.
            const fx12 sx = b.x.length(), sy = b.y.length(), sz = b.z.length();
            w.evenScale = abs(sy - sx) <= sx / 64 && abs(sz - sx) <= sx / 64;
            w.placeScale = sx;
            w.placeInverse = global.affineInverse();
        }
        const AABB box = collisionMesh ? global * collisionMesh->bounds : AABB{global.origin, {}};
        w.corners[0] = box.position;
        w.corners[1] = box.end();
        w.centre = box.getCenter();
        w.cornerCount = 2;
        break;
    }
    }
    return w;
}

bool CollisionObject3D::worldShapeCurrent() const
{
    const WorldShapeInputs &w = worldInputs_;
    return w.stamp != 0 && w.stamp == transformStamp() && !movedSincePropagate() && w.shape == shape &&
           w.mesh == collisionMesh && w.radius == radius && w.height == height && w.halfSize == halfSize;
}

void CollisionObject3D::rememberWorldShapeInputs()
{
    worldInputs_ = {transformStamp(), shape, collisionMesh, radius, height, halfSize};
}

fx12 CollisionObject3D::extentAlong(const WorldShape &w, CollisionShape3D kind, Vector3 n)
{
    switch (kind)
    {
    case CollisionShape3D::Sphere:
        return w.radius;
    case CollisionShape3D::Capsule:
        return w.radius + abs(n.dot(w.halfAxis));
    case CollisionShape3D::Box:
    {
        fx12 most = n.dot(w.corners[0] - w.centre);
        for (int i = 1; i < 8; i++)
            most = std::max(most, n.dot(w.corners[i] - w.centre));
        return most;
    }
    case CollisionShape3D::WorldBoundary:
    case CollisionShape3D::Mesh:
        break;
    }
    return 0;
}

Vector3 CollisionObject3D::boundsHalf(const WorldShape &w, CollisionShape3D kind)
{
    Vector3 h;
    for (int i = 0; i < w.cornerCount; i++)
    {
        const Vector3 d = w.corners[i] - w.centre;
        h = {std::max(h.x, abs(d.x)), std::max(h.y, abs(d.y)), std::max(h.z, abs(d.z))};
    }
    return kind == CollisionShape3D::Box || kind == CollisionShape3D::Mesh ? h : h + Vector3{w.radius, w.radius, w.radius};
}

bool CollisionObject3D::test(const WorldShape &a, CollisionShape3D shapeA, const WorldShape &b, CollisionShape3D shapeB)
{
    constexpr CollisionShape3D Box = CollisionShape3D::Box, WorldBoundary = CollisionShape3D::WorldBoundary,
                               Mesh = CollisionShape3D::Mesh;
    if (shapeA == Mesh || shapeB == Mesh)
    {
        // Only a sphere or a capsule against a mesh: boxes, boundaries and meshes don't see one.
        const WorldShape &mesh = shapeA == Mesh ? a : b;
        const WorldShape &other = shapeA == Mesh ? b : a;
        const CollisionShape3D kind = shapeA == Mesh ? shapeB : shapeA;
        if (!mesh.mesh || (kind != CollisionShape3D::Sphere && kind != CollisionShape3D::Capsule))
            return false;
        return meshNear(*mesh.mesh, mesh.place, mesh.placeInverse, mesh.evenScale ? mesh.placeScale : fx12(0),
                        other.corners[0], other.corners[other.cornerCount - 1], other.radius);
    }
    if (shapeA == WorldBoundary || shapeB == WorldBoundary)
    {
        if (shapeA == shapeB)
            return false; // two boundaries never collide (as in Godot)
        const WorldShape &plane = shapeA == WorldBoundary ? a : b;
        const WorldShape &other = shapeA == WorldBoundary ? b : a;
        const CollisionShape3D kind = shapeA == WorldBoundary ? shapeB : shapeA;
        return plane.up.dot(other.centre - plane.centre) < extentAlong(other, kind, -plane.up);
    }
    if (shapeA == Box && shapeB == Box)
        return coresOverlap(core(a), core(b));
    // One of them is a point or a segment grown by its radius: its core's distance to the other's.
    const WorldShape &round = shapeA != Box ? a : b;
    const WorldShape &other = shapeA != Box ? b : a;
    Vector3 nearest, normal;
    const fx12 d = round.cornerCount == 1
                       ? coreDistance(core(other), round.corners[0], nearest, normal)
                       : coreSegmentDistance(core(other), round.corners[0], round.corners[1], normal);
    return d < a.radius + b.radius;
}

bool CollisionObject3D::pushOut(const WorldShape &w, CollisionShape3D kind, int triangle, Vector3 a, Vector3 b,
                                fx12 radius, PushOut &out)
{
    switch (kind)
    {
    case CollisionShape3D::Sphere:
    case CollisionShape3D::Capsule:
        if (!pushOutOfSegment(a, b, radius + w.radius, w.corners[0], w.corners[w.cornerCount - 1], out))
            return false;
        out.point += out.normal * w.radius;
        return true;
    case CollisionShape3D::Box:
    {
        // Corners 1, 2 and 4 are corner 0 moved along the box's x, y and z (boxCorners).
        Vector3 axis[3];
        fx12 half[3];
        const int along[3] = {1, 2, 4};
        for (int i = 0; i < 3; i++)
        {
            const Vector3 edge = (w.corners[along[i]] - w.corners[0]) / 2;
            half[i] = edge.length();
            axis[i] = half[i] > 0 ? edge / half[i] : Vector3{};
        }
        return pushOutOfBox(a, b, radius, w.centre, axis, half, out);
    }
    case CollisionShape3D::WorldBoundary:
        return pushOutOfPlane(a, b, radius, w.centre, w.up, out);
    case CollisionShape3D::Mesh:
    {
        return w.mesh && pushOutOfMesh(w, triangle, toMeshSpace(w, a, b, radius), out);
    }
    }
    return false;
}

CollisionObject3D::MeshSegment CollisionObject3D::toMeshSpace(const WorldShape &w, Vector3 a, Vector3 b, fx12 radius)
{
    DL_ASSERT(w.evenScale, "collision mesh '%s': a Mesh body must be scaled the same along x, y and z",
              w.mesh ? w.mesh->name : "?");
    return {w.placeInverse * a, w.placeInverse * b, w.placeScale != 1 ? radius / w.placeScale : radius};
}

bool CollisionObject3D::pushOutOfMesh(const WorldShape &w, int triangle, const MeshSegment &s, PushOut &out)
{
    if (!pushOutOfMeshTriangle(*w.mesh, triangle, s.a, s.b, s.radius, out))
        return false;
    out.normal = w.place.basis * out.normal;
    if (w.placeScale != 1)
        out.normal /= w.placeScale, out.depth *= w.placeScale;
    out.point = w.place * out.point;
    return true;
}

bool CollisionObject3D::overlaps(const CollisionObject3D &other) const
{
    return test(computeWorldShape(), shape, other.computeWorldShape(), other.shape);
}

// --- The tree ---------------------------------------------------------------------------

CollisionObject3D::~CollisionObject3D()
{
    if (registeredIn_)
        registeredIn_->remove(*this, false);
}

void CollisionObject3D::engineEnterTree()
{
    Node3D::engineEnterTree();
    tree()->physics3d().add(*this);
}

void CollisionObject3D::engineExitTree()
{
    if (registeredIn_)
        registeredIn_->remove(*this);
    Node3D::engineExitTree();
}
