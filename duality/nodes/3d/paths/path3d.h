// Path3D: a curve in a 3D scene (Godot's Path3D with its Curve3D folded in), made of cubic Bezier
// segments between points, for PathFollow3D children to move along. The 3D twin of Path2D
// (nodes/2d/paths/path2d.h): the same curve code, with Vector3 points.
//
//     { "name": "Rail", "type": "Path3D", "props": {
//         "points": [[0, 0, 0], [4, 0, -4]], "outHandles": [[0, 0, -2]], "inHandles": [[0, 0, 0], [-2, 0, 0]] },
//       "children": [ { "name": "Cart", "type": "PathFollow3D", "children": [ ... ] } ] }

#pragma once

#include "duality/core/math/geometry/evenly_spaced_curve.h"
#include "duality/nodes/3d/node3d.h"

/// A curve in 3D for `PathFollow3D` children to move along: a rail, a flying enemy's route, a camera move.
///
/// The curve runs through its `points` in order, in the path's own space (world units, relative to the
/// path). Each point has two handles, relative to it: `inHandles` pull the curve as it arrives,
/// `outHandles` as it leaves. Zero handles give straight lines between the points. `closed` joins the
/// last point back to the first, for a loop. Edit it in the editor's
/// 3D view: drag a point or a handle, Ctrl+click to add a point at the end, right-click a point to remove
/// it.
///
/// To follow it, give the path a `PathFollow3D` child and put what moves under the follower. Scripts can
/// also build a path with `clearPoints()` and `addPoint()`.
///
/// The curve is measured and sampled into points `bakeInterval` apart when it is first used after a
/// change: when the scene loads, or after a script changes it. A path has up to 21 points and up to 128
/// samples; a curve too long for 128 samples at `bakeInterval` gets them further apart. Each path takes
/// about 2.3 KB of the scene memory. It draws nothing in the game.
class Path3D : public Node3D
{
    DL_NODE(Path3D, Node3D)

public:
    static constexpr int MAX_POINTS = MAX_PROPERTY_POINTS_3D; // 21: one Point3List property
    static constexpr int MAX_SAMPLES = 128;
    using Curve = EvenlySpacedCurve<Vector3, MAX_SAMPLES>;

    /// Join the last point back to the first with one more segment (its handles: the last point's out
    /// handle and the first point's in handle): a loop with no seam for a follower that loops.
    bool closed = false;

    /// The distance between the samples a follower moves between, in world units: smaller follows a
    /// tight bend more closely. A curve longer than 127 times this gets wider spacing.
    /// @range 0.05 8 0.05
    fx12 bakeInterval = fx12(0.25);

    /// The curve's points, in order, in world units relative to the path. At most 21.
    Point3List points() const { return {points_, count_}; }
    void setPoints(Point3List list);
    /// Each point's incoming handle, relative to the point: it pulls the curve as it arrives. Points past
    /// the end of this list have none.
    Point3List inHandles() const { return {inHandles_, count_}; }
    void setInHandles(Point3List list);
    /// Each point's outgoing handle, relative to the point: it pulls the curve as it leaves. Points past
    /// the end of this list have none.
    Point3List outHandles() const { return {outHandles_, count_}; }
    void setOutHandles(Point3List list);

    /// Adds a point at the end, with handles relative to it (none by default). Panics past 21 points.
    void addPoint(Vector3 position, Vector3 inHandle = {}, Vector3 outHandle = {});
    /// Removes every point.
    void clearPoints();
    /// How many points the curve has.
    int pointCount() const { return count_; }

    /// The curve's length in world units; 0 with fewer than two points.
    fx12 length() const { return curve().length(); }
    /// The point `distance` along the curve, relative to the path; clamped to the ends.
    Vector3 positionAt(fx12 distance) const { return curve().positionAt(distance); }
    /// The sampled curve (sampled now if it changed since it was last used).
    const Curve &curve() const;

protected:
    void engineEnterTree() override;

private:
    Vector3 points_[MAX_POINTS];
    Vector3 inHandles_[MAX_POINTS] = {};
    Vector3 outHandles_[MAX_POINTS] = {};
    int count_ = 0;
    mutable Curve curve_;
    mutable fx12 sampledInterval_ = 0;
    mutable bool sampledClosed_ = false;
    mutable bool dirty_ = true;
};
