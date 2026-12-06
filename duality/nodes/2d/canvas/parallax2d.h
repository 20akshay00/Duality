// Parallax2D: its descendants scroll at scrollScale times the camera's scroll
// (camera2d.h): 0.5 is half as fast, far away; 0 doesn't scroll at all
// (docs/learning/tilemaps.html, section 3).

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"

/// Its descendants scroll slower or faster than the camera, for depth (far mountains, near fog).
///
/// With a `Camera2D` moving the view, whatever is under it scrolls at `scrollScale` times the camera's
/// scroll: 1 with the world, 0.5 half as fast (far away), 0 not at all, above 1 faster (close to the
/// viewer). It does nothing without a camera. For things that must not scroll at all, a `CanvasLayer` says
/// so more plainly.
///
/// In the scene, put a `Background2D` or a `TileMapLayer` (or sprites) under it and set `scrollScale`,
/// separately along x and y:
///
///     mountains->scrollScale = Vector2{0.25_fx, 0};  // a quarter of the camera's speed, sideways only
///
/// Only the drawing is shifted: positions, `globalPosition()` and collisions stay in world pixels.
/// Parallax2Ds inside one another multiply their factors.
///
/// It is free on the DS, which scrolls each layer on its own. But the standard screen plan has two image
/// layers per screen, so at most two backgrounds or tile maps scroll at their own rates; sprites may
/// each use any factor.
class Parallax2D : public Node2D
{
    DL_NODE(Parallax2D, Node2D)

public:
    /// How much they scroll per pixel of camera scroll, along x and y: 1 with the world, 0.5 half as
    /// fast (far away), 0 not at all.
    /// @group Scrolling
    Vector2 scrollScale{1, 1};
};
