// Marker2D: a named point in a scene (Godot's): a spawn point, a path's corner, where
// a projectile leaves a gun. It draws nothing in the game; the editor draws it as a
// cross `gizmoExtents` pixels from the centre each way. Code finds it by name and
// reads its globalPosition().
//
// The map converter (docs/learning/tilemaps.html) makes one for each Tiled object that has
// no class: a point, or a shape's centre.

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"

/// A named point: a spawn point, a path's corner, where a shot leaves a gun. It draws nothing in the
/// game; code finds it by name.
///
/// A map's Tiled objects without a class become Marker2Ds.
///
/// Use it to keep a position in the scene rather than in code, where a designer can move it: where the
/// player starts, where enemies appear, the corners of a patrol. A plain `Node2D` would do the same; a
/// marker says what it is for, and the editor draws it as a cross `gizmoExtents` pixels each way.
///
/// Place it in the scene file or the editor, or in Tiled as an object with no class: the marker goes at
/// the point, or the middle of the object's box. Code reads its `globalPosition()`, usually through
/// a `NodeRef`:
///
///     NodeRef<Marker2D> muzzle;                   // set in the scene file: "Gun/Muzzle"
///     shot->position = muzzle->globalPosition();  // where the shot leaves the gun
///
/// It draws nothing and takes no sprite or video memory; it costs only its share of the scene memory.
class Marker2D : public Node2D
{
    DL_NODE(Marker2D, Node2D)

public:
    /// How large the editor draws its cross, in pixels from the centre each way. No effect in the game.
    /// @range 1 64
    int gizmoExtents = 10; // the editor's cross, in pixels each way from the centre (no effect in the game)
};
