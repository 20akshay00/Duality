// StaticBody3D: a 3D body that never moves by itself: floors, walls, crates (physics_body3d.h).

#pragma once

#include "duality/nodes/3d/physics/physics_body3d.h"

/// A 3D body that doesn't move by itself: floors, walls, crates, platforms.
///
/// It blocks every body whose `mask` includes its `layer`. Give it a shape in the scene: `shape`, then
/// `radius`, `halfSize` or `height`. A world boundary makes an endless floor.
///
///     { "name": "Floor", "type": "StaticBody3D",
///       "props": { "shape": "Box", "halfSize": [8, 0.5, 8], "position": [0, -0.5, 0] } }
///
/// It may still be moved: by a tween, a `PathFollow3D` above it, an animation, or its own code setting
/// `position` or `rotation`. It then carries the `CharacterBody3D`s standing on it and pushes those in its
/// way (a lift, a sliding door, a press). A move of more than 1 metre in one frame is a jump to a new place,
/// and carries and pushes nobody.
///
/// Each static body is one more object that every query and every area looks at.
class StaticBody3D : public PhysicsBody3D
{
    DL_NODE(StaticBody3D, PhysicsBody3D)
};
