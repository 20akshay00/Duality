#include "duality/nodes/3d/physics/spring_arm3d.h"

#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

DL_TYPE(SpringArm3D,
        DL_FIELD(springLength),
        DL_FIELD(margin),
        DL_FIELD(mask),
        DL_FIELD(exclude),
        DL_FIELD(extendEase));

void SpringArm3D::engineEnterTree()
{
    current_ = springLength; // at full length on its first frame, unless something is in the way
}

InheritedState SpringArm3D::propagate(InheritedState fromParent)
{
    const InheritedState out = Node3D::propagate(fromParent); // this frame's global transform
    fx12 reach = springLength;
    if (springLength > 0 && isInsideTree()) // SceneTree::setRoot propagates once before the nodes enter
    {
        const Transform3D &place = globalTransform();
        RayQuery3D ray;
        ray.from = place.origin;
        ray.to = place * Vector3{0, 0, springLength};
        ray.mask = mask;
        ray.exclude = exclude.get();
        if (const PhysicsHit3D hit = tree()->physics3d().raycast(ray))
            reach = std::max(springLength * hit.t - margin, fx12(0));
    }
    // In at once; back out eased, so a pillar passing behind doesn't snap the camera.
    current_ = reach < current_ ? reach : current_ + (reach - current_) * extendEase;
    for (Node &child : children())
        if (Node3D *c = child.as<Node3D>())
            c->position = {0, 0, current_};
    return out;
}
