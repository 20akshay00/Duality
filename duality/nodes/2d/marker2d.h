// Marker2D: a named point in a scene (Godot's): a spawn point, a path's corner, where
// a projectile leaves a gun. It draws nothing in the game; the editor draws it as a
// cross `gizmoExtents` pixels from the centre each way. Code finds it by name and
// reads its globalPosition().
//
// The map converter (docs/tilemaps.html) makes one for each Tiled object that has
// no class: a point, or a shape's centre.

#pragma once

#include "duality/nodes/2d/node2d.h"

/// A named point: a spawn point, a path's corner, where a shot leaves a gun. It draws nothing in the
/// game; code finds it by name.
///
/// The map converter makes one for each Tiled object without a class.
class Marker2D : public Node2D
{
    DL_NODE(Marker2D, Node2D)

public:
    /// How large the editor draws its cross, in pixels from the centre each way. No effect in the game.
    /// @range 1 64
    int gizmoExtents = 10; // the editor's cross, in pixels each way from the centre (no effect in the game)
};
