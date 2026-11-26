// Marker2D: a named point in a scene (Godot's): a spawn point, a path's corner, where
// a projectile leaves a gun. It draws nothing in the game; the editor draws it as a
// cross `gizmoExtents` pixels from the centre each way. Code finds it by name and
// reads its globalPosition().
//
// The map converter (docs/tilemaps.html) makes one for each Tiled object that has
// no class: a point, or a shape's centre.

#pragma once

#include "duality/nodes/2d/node2d.h"

class Marker2D : public Node2D
{
    DL_NODE(Marker2D, Node2D)

public:
    int gizmoExtents = 10; // the editor's cross, in pixels each way from the centre (no effect in the game)
};
