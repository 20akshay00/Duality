// StaticBody2D: a body that never moves by itself: walls, floors, bricks
// (physics_body2d.h; docs/learning/physics.html).

#pragma once

#include "duality/nodes/2d/physics/physics_body2d.h"

/// A body that doesn't move by itself: walls, floors, platforms.
///
/// It blocks every body whose `mask` includes its `layer`: a level's solid parts, a door, the bricks of a
/// breakout game. It adds nothing to `PhysicsBody2D` but its purpose. Ground drawn with a `TileMapLayer`
/// needs no static bodies, since the layer's tiles block bodies themselves.
///
/// Give it a shape in the scene: `shape`, then `radius`, `halfSize` or the polygon's points. A world
/// boundary makes an endless floor or wall, and `oneWay` a platform to jump up through.
///
///     { "name": "WallLeft", "type": "StaticBody2D",
///       "props": { "shape": "Rect", "halfSize": [8, 240], "position": [-8, 224] } }
///
/// It may still be moved: by a tween, a `PathFollow2D` above it, an animation, or its own code setting
/// `position` or `rotation`. It then carries the `CharacterBody2D`s standing on it and pushes those in its
/// way (a lift, a sliding door, a press). A move of more than 16 pixels in one frame is a jump to a new
/// place, and carries and pushes nobody.
///
/// Each static body is one more object that every query and every area looks at, so a large
/// level is cheaper as tiles than as hundreds of bodies.
class StaticBody2D : public PhysicsBody2D
{
    DL_NODE(StaticBody2D, PhysicsBody2D)
};
