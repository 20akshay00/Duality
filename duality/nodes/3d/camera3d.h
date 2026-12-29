// Camera3D: where the 3D world is seen from (docs/learning/3d.html, section 5f). The current camera of the
// main engine's tree draws its 3D picture: the 3D renderer (nodes/servers/renderer_3d.h) loads its
// projection, then each mesh relative to it.
//
// Which camera is current: setting `current` on one clears it on the others in the same tree
// (so in a scene file the last one marked wins); with none marked, the first Camera3D in the tree
// is used. Without any camera nothing 3D is drawn.

#pragma once

#include "duality/core/math/linalg/projection.h"
#include "duality/nodes/3d/node3d.h"

#include <cstdint>

class MeshInstance3D;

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
/// A scene that shows 3D needs one: without a camera nothing 3D is drawn. With several, the one made
/// current is used (`setCurrent()`; in a scene file the last one marked wins), else the first in the
/// tree, so switching to a cut-scene's view is `cutsceneCamera->setCurrent(true)`. To follow something,
/// make the camera a child of it, or of a pivot `Node3D` the game turns.
///
/// `projection` chooses Perspective, where `fov` sets how much is seen from the bottom of the screen to
/// the top (75 degrees by default), or Orthogonal, where `size` sets it in metres. `zNear` and `zFar` cut
/// away what is nearer or further. The depth buffer (one distance per pixel, deciding which surface is
/// in front) spreads its precision between them: keep `zNear` as large and `zFar` as small as the game
/// allows, so that surfaces close together don't flicker through each other.
///
///     { "name": "Camera", "type": "Camera3D", "parent": "Pivot",
///       "props": { "position": [0, 0, 7], "zNear": 0.25, "zFar": 40, "current": true } }
///
/// The DS has one 3D engine, attached to the main 2D engine, so 3D shows on the main engine's screen only:
/// the top one unless the game has swapped the screens. The current camera of that screen's scene draws
/// the picture, which fills the screen (256 x 192 pixels) as one background layer; the screen plan must
/// give that layer (BG0) to 3D. Sprites and other layers can be in front of the picture or behind it.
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
    Projection cameraProjection(fx12 aspect) const; // width / height (a SubViewport's: 1)
    /// The size of one screen pixel, in metres, on something `distance` metres in front of the camera
    /// (along its view): a Sprite3D's `pixelSize` that shows one texel as one pixel there.
    ///
    ///     hero->pixelSize = camera->pixelSizeAt(4);  // pixel-exact 4 m away
    ///
    /// Orthogonal: `size` / 192, at any distance.
    fx12 pixelSizeAt(fx12 distance) const;

    /// Where the line through a point of the screen starts, in global coordinates: the camera's position
    /// (Perspective), or the point on the near plane under it (Orthogonal). `screenPoint` is in pixels of
    /// the screen the 3D picture is on (0..256, 0..192, y down), so a touch on the bottom screen maps
    /// directly when 3D is shown there. With projectRayNormal: the line a touch points along, for a raycast
    /// or `geometry3d::rayIntersectsPlane`.
    Vector3 projectRayOrigin(Vector2 screenPoint) const;
    /// The direction (length 1, global) of the line through a point of the screen, away from the camera.
    /// See projectRayOrigin.
    Vector3 projectRayNormal(Vector2 screenPoint) const;
    /// Where a point (global coordinates) shows on the screen, in pixels of the screen the 3D picture is
    /// on (0..256, 0..192, y down; outside that range when off the screen): the way back from
    /// projectRayOrigin. For a speech bubble over a character, or a marker over a goal. A point behind
    /// the camera has no place on the screen: check isPositionBehind first.
    ///
    ///     if (!camera->isPositionBehind(hero->globalPosition()))
    ///         arrow->position = camera->unprojectPosition(hero->globalPosition());
    Vector2 unprojectPosition(Vector3 globalPoint) const;
    /// Whether a point (global coordinates) is behind the camera, or level with it (Perspective), so not
    /// on the screen. Orthogonal: behind the camera's plane.
    bool isPositionBehind(Vector3 globalPoint) const;
    /// The nearest visible MeshInstance3D under a point of the screen (pixels, as projectRayOrigin), among
    /// those whose `layers` share a bit with `layers`; nullptr if none.
    ///
    /// Tested on the DS's geometry engine by the mesh's bounding box, a few pixels around the point:
    /// quick, but a mesh's empty corners count as hits. For an exact hit on a shape, cast a ray from
    /// projectRayOrigin along projectRayNormal (PhysicsServer3D). Works from process(); nullptr when the
    /// geometry engine is busy, which happens only in the middle of the frame's drawing.
    ///
    ///     const input::Touch &t = input::touch();
    ///     if (t.pressed)
    ///         if (MeshInstance3D *hit = camera->pickMesh(Vector2{t.x, t.y}))
    ///             hit->visible = false;
    MeshInstance3D *pickMesh(Vector2 screenPoint, int layers = -1) const;

    // The camera drawn from in the tree under `root`: the first marked current, else the first
    // Camera3D (tree order); nullptr without one.
    static const Camera3D *currentIn(const Node &root);

protected:
    void engineEnterTree() override;

private:
    void clearOthers(); // in this tree
    bool current_ = false;
};
