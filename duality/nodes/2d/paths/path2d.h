// Path2D: a curve in the scene (Godot's Path2D with its Curve2D folded in), made of cubic Bezier
// segments between points, for PathFollow2D children to move along.
//
//     { "name": "Patrol", "type": "Path2D", "props": {
//         "points": [[0, 0], [120, 0], [120, 80]],
//         "inHandles": [[0, 0], [-40, 0], [0, 0]],
//         "outHandles": [[0, 0], [40, 0], [0, 0]] },
//       "children": [ { "name": "Follow", "type": "PathFollow2D", "children": [ ... ] } ] }
//
// The scene file keeps the points and handles; the curve is sampled into evenly spaced points
// (core/math/geometry/evenly_spaced_curve.h) the first time it is used after a change, so following it is
// a table lookup. Sampled once on the DS when the scene loads, not every frame.

#pragma once

#include "duality/core/math/geometry/evenly_spaced_curve.h"
#include "duality/nodes/2d/canvas/node2d.h"

/// A curve for `PathFollow2D` children to move along: a patrol route, a rail, an enemy's attack run.
///
/// The curve runs through its `points` in order, in the path's own space (pixels, relative to the path).
/// Each point has two handles, relative to it: `inHandles` pull the curve as it arrives, `outHandles`
/// as it leaves. Zero handles give straight lines between the points. `closed` joins the last point back
/// to the first, for a loop. Draw and edit it in the editor:
/// Ctrl+click adds a point at the end, a right-click on a point removes it, and dragging a point or a
/// handle reshapes the curve.
///
/// To follow it, give the path a `PathFollow2D` child and put what moves under the follower. Scripts can
/// also build a path with `clearPoints()` and `addPoint()`.
///
/// The curve is measured and sampled into points `bakeInterval` pixels apart when it is first used after
/// a change: when the scene loads, or after a script changes it. A path has up to 31 points and up to 128
/// samples; a curve too long for 128 samples at `bakeInterval` gets them further apart. Each path takes
/// about 1.8 KB of the scene memory. It draws nothing in the game.
class Path2D : public Node2D
{
    DL_NODE(Path2D, Node2D)

public:
    static constexpr int MAX_POINTS = MAX_PROPERTY_POINTS; // 31: one PointList property
    static constexpr int MAX_SAMPLES = 128;
    using Curve = EvenlySpacedCurve<Vector2, MAX_SAMPLES>;

    /// Join the last point back to the first with one more segment (its handles: the last point's out
    /// handle and the first point's in handle): a loop with no seam for a follower that loops.
    bool closed = false;

    /// The distance between the samples a follower moves between, in pixels: smaller follows a tight
    /// bend more closely. A curve longer than 127 times this gets wider spacing.
    /// @range 1 64 1
    fx12 bakeInterval = 4;

    /// The curve's points, in order, in pixels relative to the path. At most 31.
    PointList points() const { return {points_, count_}; }
    void setPoints(PointList list);
    /// Each point's incoming handle, relative to the point: it pulls the curve as it arrives. Points past
    /// the end of this list have none.
    PointList inHandles() const { return {inHandles_, count_}; }
    void setInHandles(PointList list);
    /// Each point's outgoing handle, relative to the point: it pulls the curve as it leaves. Points past
    /// the end of this list have none.
    PointList outHandles() const { return {outHandles_, count_}; }
    void setOutHandles(PointList list);

    /// Adds a point at the end, with handles relative to it (none by default). Panics past 31 points.
    void addPoint(Vector2 position, Vector2 inHandle = {}, Vector2 outHandle = {});
    /// Removes every point.
    void clearPoints();
    /// How many points the curve has.
    int pointCount() const { return count_; }

    /// The curve's length in pixels; 0 with fewer than two points.
    fx12 length() const { return curve().length(); }
    /// The point `distance` pixels along the curve, relative to the path; clamped to the ends.
    Vector2 positionAt(fx12 distance) const { return curve().positionAt(distance); }
    /// The sampled curve (sampled now if it changed since it was last used).
    const Curve &curve() const;

protected:
    void engineEnterTree() override;

private:
    Vector2 points_[MAX_POINTS];
    Vector2 inHandles_[MAX_POINTS] = {};
    Vector2 outHandles_[MAX_POINTS] = {};
    int count_ = 0;
    mutable Curve curve_;
    mutable fx12 sampledInterval_ = 0;
    mutable bool sampledClosed_ = false;
    mutable bool dirty_ = true;
};
