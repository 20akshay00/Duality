// BonePose: one bone of a skeleton, posed (docs/learning/3d.html, section 5m; docs/3d-plan.md, 3D-14). The
// method is DSMA's (DS Model Animation, Antonio Nino Diaz; credited in CREDITS.md, "Referenced"):
//
// A skinned mesh's vertices are stored in their bone's own space (the converter applies the bone's
// inverse bind matrix), and each vertex follows one bone. Before the mesh is drawn, every bone's
// matrix goes into a slot of the geometry engine's matrix stack (renderer_3d.cpp); the mesh's
// packed commands restore a bone's slot before that bone's vertices. So a frame of animation costs
// the CPU one small matrix per bone, and the hardware transforms every vertex.
//
// A pose is the bone's place in the model's space, not relative to its parent: no walk down the
// bone hierarchy on the DS. Two poses blend linearly, the rotation too (a normalised straight
// blend without the normalising, as DSMA: close poses stay close to unit length; between poses far
// apart the bone turns a little short of halfway, and the joint, its position blended in a straight
// line, cuts inside its arc: docs/learning/3d.html 5m shows how much).

#pragma once

#include "duality/core/math/linalg/basis.h"
#include "duality/core/math/linalg/gx_matrix.h"
#include "duality/core/math/linalg/transform3d.h"

#include <cstdint>

struct BonePose
{
    int16_t position[3]; // 4.12: the model's units divided by 2^scaleShift, like its meshes' vertices
    int16_t rotation[4]; // a unit quaternion x, y, z, w, 4.12

    constexpr bool operator==(const BonePose &) const = default;

    Quaternion quaternion() const
    {
        return {fx12::fromRaw(rotation[0]), fx12::fromRaw(rotation[1]), fx12::fromRaw(rotation[2]),
                fx12::fromRaw(rotation[3])};
    }
    Vector3 origin() const
    {
        return {fx12::fromRaw(position[0]), fx12::fromRaw(position[1]), fx12::fromRaw(position[2])};
    }
    // As a transform of the model's (stored) space: the matrix the renderer multiplies in.
    Transform3D transform() const { return {Basis::fromQuaternion(quaternion()), origin()}; }
    GxMatrix4x3 gxMatrix() const { return transform().toGx(); }
};

// From `a` (weight 0) to `b` (weight 1), every number in a straight line. Rotations take the shorter
// way round (q and -q are the same turn).
constexpr BonePose blendPoses(const BonePose &a, const BonePose &b, fx12 weight)
{
    const int32_t w = weight.raw();
    auto lerp = [w](int32_t from, int32_t to) { return int16_t(from + (((to - from) * w) >> 12)); };
    int32_t dot = 0;
    for (int i = 0; i < 4; i++)
        dot += int32_t(a.rotation[i]) * b.rotation[i];
    const int32_t sign = dot < 0 ? -1 : 1;
    BonePose out{};
    for (int i = 0; i < 3; i++)
        out.position[i] = lerp(a.position[i], b.position[i]);
    for (int i = 0; i < 4; i++)
        out.rotation[i] = lerp(a.rotation[i], sign * b.rotation[i]);
    return out;
}
