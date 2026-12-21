// OrbitCamera: the editor's own point of view in the 3D view (docs/learning/3d.html, section 5k), Godot's way:
// it circles a pivot point at a distance, turned by a yaw (around the world's y) and a pitch (up and
// down). Plain maths in floats, no ImGui: tested in tests/editor/canvas/.
//
//   middle drag         orbit()       turn around the pivot
//   Shift+middle drag   pan()         move the pivot across the view (also Space + drag)
//   wheel               zoom()        nearer or further (the distance, by a factor)
//   right drag          look()        turn the view around the eye (the pivot moves)
//   right + W A S D Q E fly()         move eye and pivot together
//   F                   frame()       the pivot on a sphere, at a distance that shows it whole
//   numpad 1 / 3 / 7    setView()     front, right, top (Ctrl: back, left, bottom); 5 orthogonal
//
// The view is handed to the engine as fixed point (viewPoint()): the same renderer as the game's,
// at the view's size. The editor draws its lines (grid, axes, gizmos) over it with project().

#pragma once

#include "duality/nodes/servers/renderer_3d.h"

struct Vec3f
{
    float x = 0, y = 0, z = 0;
};

inline Vec3f operator+(Vec3f a, Vec3f b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3f operator-(Vec3f a, Vec3f b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3f operator*(Vec3f a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(Vec3f a, Vec3f b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The camera's axes in the world: right (x), up (y), back (z; it looks along -back).
struct OrbitAxes
{
    Vec3f right, up, back;
};

// Named views (numpad).
enum class OrbitView
{
    Front, // from +z, looking along -z
    Back,
    Right, // from +x
    Left,
    Top,   // from +y, looking down
    Bottom,
};

class OrbitCamera
{
public:
    static constexpr float FOV_DEGREES = 70.0f; // from the bottom of the view to the top
    static constexpr float MIN_DISTANCE = 0.05f, MAX_DISTANCE = 500.0f;
    static constexpr float MAX_PITCH = 1.5697963f; // just under 90 degrees: the axes stay defined

    Vec3f pivot;
    float yaw = 0.6f;    // radians, around +y; 0 looks along -z
    float pitch = -0.45f; // radians; negative looks down
    float distance = 6.0f;
    bool orthogonal = false;

    OrbitAxes axes() const;
    Vec3f eye() const { return pivot + axes().back * distance; }

    // Mouse deltas in pixels; `viewHeight` in pixels (pan moves the pivot with the cursor).
    void orbit(float dx, float dy);
    void pan(float dx, float dy, float viewHeight);
    void zoom(float wheelSteps); // positive: nearer
    void look(float dx, float dy);
    // Move along the view's axes, in metres (right, up, forward).
    void fly(float right, float up, float forward);
    // Shows a sphere whole.
    void frame(Vec3f centre, float radius);
    void setView(OrbitView view);

    // The near and far distances drawn: around the pivot's distance.
    float zNear() const;
    float zFar() const;
    // The height of the view at the pivot, in metres (the orthogonal view's size).
    float viewHeightAtPivot() const;

    // The engine's view: fixed point transform and projection for a view of `width` x `height` pixels.
    renderer_3d::ViewPoint viewPoint(int width, int height) const;

    // A world point to a view pixel (top-left origin), false if it is behind the near plane.
    bool project(Vec3f world, float width, float height, float &x, float &y) const;
    // A line's visible part in view pixels: clipped against the near plane. False if none is.
    // `d0` / `d1` (if given): the ends' distances in front of the eye (depthOf).
    bool projectLine(Vec3f a, Vec3f b, float width, float height, float &x0, float &y0, float &x1, float &y1,
                     float *d0 = nullptr, float *d1 = nullptr) const;
    // Back to the view a scene opens with (looking down at the origin from the front right).
    void reset() { *this = OrbitCamera{}; }
    // Distance in front of the eye along the view direction (negative: behind it).
    float depthOf(Vec3f world) const;
    // The ray through view pixel (x, y) of a `width` x `height` view: it starts at `from` (the eye,
    // or on the eye's plane when orthogonal) and goes along the unit `direction`.
    void ray(float x, float y, float width, float height, Vec3f &from, Vec3f &direction) const;
    // How many metres a pixel spans at `world`'s distance in a view `height` pixels high.
    float metresPerPixel(Vec3f world, float height) const;
};
