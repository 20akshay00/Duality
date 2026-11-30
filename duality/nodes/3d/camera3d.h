// Camera3D: where the 3D world is seen from (docs/3d.html, section 5f). The current camera of the
// main engine's tree draws its 3D picture: the 3D renderer (nodes/tree/renderer_3d.h) loads its
// projection, then each mesh relative to it.
//
// Which camera is current: setting `current` on one clears it on the others in the same tree
// (so in a scene file the last one marked wins); with none marked, the first Camera3D in the tree
// is used. Without any camera nothing 3D is drawn.

#pragma once

#include "duality/core/math/projection.h"
#include "duality/nodes/3d/node3d.h"

#include <cstdint>

/// How a Camera3D maps the world onto the screen.
enum class CameraProjection : uint8_t
{
    /// Things further away look smaller, as through an eye (`fov` sets how wide).
    Perspective,
    /// Things keep their size however far away they are (`size` sets how much is seen).
    Orthogonal,
};

DL_ENUM(CameraProjection,
        DL_ENUM_VALUE(CameraProjection, Perspective),
        DL_ENUM_VALUE(CameraProjection, Orthogonal))

/// The point of view the 3D world is drawn from: it looks along its own -z, its up is its y.
///
/// The current camera of the top screen's scene draws the 3D picture (one per scene; the 3D layer must be
/// in the screen plan). The picture fills the screen, 256 x 192 pixels.
class Camera3D : public Node3D
{
    DL_NODE(Camera3D, Node3D)

public:
    /// Perspective (further is smaller) or Orthogonal (sizes stay the same).
    CameraProjection projection = CameraProjection::Perspective;
    /// How much the camera sees from the bottom of the screen to the top, in degrees (Perspective).
    /// @range 1 179
    /// @showIf projection Perspective
    int fov = 6827; // binary radians: 75 degrees
    /// How much the camera sees from the bottom of the screen to the top, in metres (Orthogonal).
    /// @showIf projection Orthogonal
    fx12 size = 1;
    /// The nearest distance drawn, in metres: anything closer is cut away.
    ///
    /// The depth buffer's precision is spread between zNear and zFar: keep zNear as large as the game allows
    /// (and zFar as small) so that surfaces close together don't flicker through each other.
    fx12 zNear = fx12(1) / 10;
    /// The furthest distance drawn, in metres: anything further is cut away.
    fx12 zFar = 100;

    /// Whether this is the camera the 3D world is drawn from. Making a camera current makes the others in
    /// its scene not current.
    bool isCurrent() const { return current_; }
    /// Makes this camera the one the 3D world is drawn from (true), or stops it being so (false).
    void setCurrent(bool current);

    /// The camera's projection: what turns a point in front of it into a place on the screen.
    Projection cameraProjection() const;

    // The camera drawn from in the tree under `root`: the first marked current, else the first
    // Camera3D (tree order); nullptr without one.
    static const Camera3D *currentIn(const Node &root);

protected:
    void engineEnterTree() override;

private:
    void clearOthers(); // in this tree
    bool current_ = false;
};
