// TransformGizmo3D: the 3D view's move, rotate and scale handles (3D-13, docs/learning/3d.html section 5l),
// Godot's way, one tool at a time (the canvas's W / E / R):
//
//   Move (W)    an arrow along each axis (drag: along it only) and a square for each pair of axes
//               (drag: across that plane)
//   Rotate (E)  a ring around each axis, and an outer ring around the line of sight
//   Scale (R)   an arm with a box along each of the node's own axes, and a box at the centre for all
//               three at once
//
// Move and rotate use the world's axes, or the node's own (`localAxes`, the canvas's T); scale always
// uses the node's own. The gizmo keeps the same size on screen whatever its distance.
//
// The drag's maths, in floats (the editor's, not the DS's):
//   - along an axis: the point of the axis nearest the ray under the cursor; the distance moved is
//     how far that point went;
//   - across a plane: where the ray meets the plane;
//   - around a ring: the angle the cursor turned around the gizmo's centre on the screen, signed by
//     which way the axis faces the viewer;
//   - a scale arm: the ratio of the nearest point's distances now and at the start.
// Snapping (Snap3D) rounds what the drag adds (a distance, an angle, a factor), not the result, as
// Godot does: a node half a metre off the grid stays half a metre off it.
//
// The node's new values are worked out in its parent's space (a move through the parent's inverse,
// a turn about the world's axis seen from the parent), then rounded the way the scene file writes
// them: positions to the millimetre, angles to a hundredth of a degree (YXZ, each in -180..180),
// scales to fx12 and three decimals. Plain C++ (no ImGui): tested in tests/editor/canvas/.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"  // OrderedJson
#include "editor/canvas/view_2d/canvas_view.h" // CanvasPoint
#include "editor/canvas/view_3d/orbit_camera.h"

#include <string>
#include <vector>

enum class Gizmo3DTool
{
    Move,
    Rotate,
    Scale,
};

enum class Gizmo3DHandle
{
    None,
    MoveX,
    MoveY,
    MoveZ,
    MoveYZ, // across the plane of y and z (the one facing x)
    MoveXZ,
    MoveXY,
    RotateX,
    RotateY,
    RotateZ,
    RotateView, // around the line of sight
    ScaleX,
    ScaleY,
    ScaleZ,
    ScaleAll,
};

// A node's transform relative to its parent, in the scene file's units.
struct Transform3DValues
{
    Vec3f position;           // metres
    Vec3f rotation;           // degrees, YXZ
    Vec3f scale{1, 1, 1};
};

// A 3 x 3 matrix, m[row][column], acting on column vectors.
struct Matrix3f
{
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Vec3f column(int c) const { return {m[0][c], m[1][c], m[2][c]}; }
    Vec3f operator*(Vec3f v) const;
    Matrix3f operator*(const Matrix3f &o) const;
    // The inverse (the identity if it has none).
    Matrix3f inverse() const;

    // Godot's YXZ order: Ry(y) * Rx(x) * Rz(z), angles in degrees.
    static Matrix3f fromEulerDegrees(Vec3f degrees);
    // A turn of `degrees` about the unit `axis` (counter-clockwise when it points at the viewer).
    static Matrix3f fromAxisAngle(Vec3f axis, float degrees);
    static Matrix3f fromColumns(Vec3f x, Vec3f y, Vec3f z);
    // The YXZ angles of a pure rotation, degrees, each in -180..180 (straight up or down: z is 0).
    Vec3f eulerDegrees() const;
};

// An affine transform in floats: p -> linear * p + origin.
struct Affine3f
{
    Matrix3f linear;
    Vec3f origin;
    Vec3f apply(Vec3f p) const { return linear * p + origin; }
    Vec3f inverseApply(Vec3f p) const { return linear.inverse() * (p - origin); }
    Affine3f operator*(const Affine3f &o) const { return {linear * o.linear, linear * o.origin + origin}; }
    // The transform the values make (position, YXZ rotation, scale).
    static Affine3f of(const Transform3DValues &values);
};

// Snapping: what a drag adds is rounded to these steps when `on`.
struct Snap3D
{
    bool on = true;
    float metres = 1, degrees = 15, scalePercent = 10;
};

// A handle as drawn, in view pixels (top-left origin).
struct GizmoShape
{
    enum class Form
    {
        Arrow,    // points: base, tip
        Square,   // points: four corners
        Ring,     // points: a closed line; nearSide: each point on the viewer's half
        ScaleArm, // points: base, tip (a box there)
        Centre,   // points: the centre (a box there)
    };
    Gizmo3DHandle handle = Gizmo3DHandle::None;
    Form form = Form::Arrow;
    int axis = 3; // 0 x, 1 y, 2 z (its colour); 3 none (the view ring, all three)
    std::vector<CanvasPoint> points;
    std::vector<bool> nearSide;
};

// An arrow key's step along the ground in the world, one metre long: `right` and `forward` are -1, 0 or
// 1 as seen from the camera, along the x and z axes closest to its view.
Vec3f groundStep(const OrbitCamera &camera, int right, int forward);

class TransformGizmo3D
{
public:
    // Where it stands: the node's parent's global transform and the node's own values.
    void place(const Affine3f &parent, const Transform3DValues &local);
    // The handles of `tool` in a `width` x `height` view, arms `armPixels` long. Handles seen end on
    // (an arrow at the viewer, a plane edge on) are left out: they can't be dragged usefully.
    std::vector<GizmoShape> shapes(Gizmo3DTool tool, bool localAxes, const OrbitCamera &camera, float width,
                                   float height, float armPixels) const;
    // The handle under `mouse`, or None (only a few pixels from a handle count).
    static Gizmo3DHandle pick(const std::vector<GizmoShape> &shapes, CanvasPoint mouse);

    void begin(Gizmo3DHandle handle, bool localAxes, const OrbitCamera &camera, float width, float height,
               CanvasPoint mouse);
    // The node's values with the mouse at `mouse`, rounded as the file writes them.
    Transform3DValues drag(const OrbitCamera &camera, float width, float height, CanvasPoint mouse,
                           const Snap3D &snap);
    // Another selected node taken along by the drag that gave `now`: its values from its parent's
    // global transform and its own values at the start. A move shifts it as far in the world; a turn or a
    // scale is about its own origin, along its own axes where the drag was along the main node's.
    Transform3DValues follow(const Affine3f &parent, const Transform3DValues &start, const Transform3DValues &now) const;
    bool dragging() const { return handle_ != Gizmo3DHandle::None; }
    Gizmo3DHandle handle() const { return handle_; }
    const Transform3DValues &startValues() const { return start_; }
    void end() { handle_ = Gizmo3DHandle::None; }

    // The scene file's values that differ from the start's ({} if none), and the step's name ("Move Crate").
    OrderedJson changes(const Transform3DValues &now, const std::string &nodeName, std::string &label) const;

    // The file's forms of values.
    static OrderedJson positionValue(Vec3f metres);
    static OrderedJson rotationValue(Vec3f degrees);
    static OrderedJson scaleValue(Vec3f scale);
    // Rounded as those write them.
    static Transform3DValues rounded(const Transform3DValues &values);

private:
    // The gizmo's three axes: the world's, or the node's own (unit length).
    void axes(bool localAxes, Vec3f out[3]) const;

    Affine3f parent_;
    Transform3DValues local_;
    Vec3f origin_; // in the world

    Gizmo3DHandle handle_ = Gizmo3DHandle::None;
    Transform3DValues start_;
    Vec3f dragAxes_[3];
    Vec3f rotateAxis_;          // in the world
    float degrees_ = 0;         // the turn about it so far, snapped
    bool localAxes_ = false;    // the drag is along the node's own axes
    float startAlong_ = 0;      // an axis drag: the nearest point's distance along the axis at the start
    Vec3f startOnPlane_;        // a plane drag: where the ray met the plane at the start
    bool startHit_ = false;     // ... and whether it did
    CanvasPoint centre_;        // the gizmo's centre on the screen
    float lastAngle_ = 0, turned_ = 0; // a ring drag: radians
    float startDistance_ = 1;   // the uniform scale: the mouse's distance from the centre at the start
};
