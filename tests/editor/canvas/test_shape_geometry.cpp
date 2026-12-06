// Tests for the canvas's collision shape geometry (editor/canvas/view_2d/gizmos/shape_geometry.h):
// shapes in node space as the engine builds them, hit tests, the engine's polygon rules,
// where a new point goes, and values as scene files write them.

#include "editor/canvas/view_2d/gizmos/shape_geometry.h"
#include "tests/check.h"

TEST(shape_geometry_builds_shapes_as_the_engine_does)
{
    ShapeParams circle;
    circle.kind = CollisionShape::Circle;
    circle.radius = 6;
    LocalShape c = localShape(circle);
    CHECK(c.points.size() == 1 && c.radius == 6);

    ShapeParams rect;
    rect.kind = CollisionShape::Rect;
    rect.half = {10, 4};
    LocalShape r = localShape(rect);
    CHECK(r.points.size() == 4 && r.radius == 0);
    CHECK(r.points[0].x == -10 && r.points[0].y == -4 && r.points[2].x == 10 && r.points[2].y == 4);

    // A capsule: its end circles' centres, height/2 - radius from the middle.
    ShapeParams capsule;
    capsule.kind = CollisionShape::Capsule;
    capsule.radius = 4;
    capsule.height = 20;
    LocalShape k = localShape(capsule);
    CHECK(k.points.size() == 2 && k.points[0].y == -6 && k.points[1].y == 6 && k.radius == 4);
    capsule.height = 8; // no longer than it is wide: a circle
    CHECK(localShape(capsule).points.size() == 1);

    ShapeParams boundary;
    boundary.kind = CollisionShape::WorldBoundary;
    CHECK(localShape(boundary).points.empty());
}

TEST(shape_geometry_hit_tests_inside_and_on_the_rim)
{
    ShapeParams circle;
    circle.radius = 8;
    const LocalShape c = localShape(circle);
    CHECK(shapeContains(c, {5, 5}));
    CHECK(!shapeContains(c, {7, 7}));

    ShapeParams tri;
    tri.kind = CollisionShape::Polygon;
    tri.polygon = {{0, 0}, {16, 0}, {0, 16}};
    const LocalShape t = localShape(tri);
    CHECK(shapeContains(t, {3, 3}));
    CHECK(shapeContains(t, {8, 0})); // on an edge
    CHECK(!shapeContains(t, {12, 12}));
}

TEST(shape_geometry_refuses_polygons_the_engine_would_panic_on)
{
    CHECK(polygonProblem({{0, 0}, {16, 0}, {16, 16}, {0, 16}}).empty());
    CHECK(polygonProblem({{0, 0}, {0, 16}, {16, 16}, {16, 0}}).empty()); // the other way round
    CHECK(!polygonProblem({{0, 0}, {16, 0}, {4, 4}, {0, 16}}).empty()); // a dent
    CHECK(!polygonProblem({{0, 0}, {16, 0}, {16, 0}, {0, 16}}).empty()); // a repeated point
    CHECK(polygonProblem({}) == "a polygon needs points");
    std::vector<CanvasPoint> nine;
    for (int i = 0; i < 9; i++)
        nine.push_back({float(i), float(i * i)});
    CHECK(polygonProblem(nine).find("at most 8") != std::string::npos);
}

TEST(shape_geometry_inserts_a_point_after_the_nearest_edge)
{
    const std::vector<CanvasPoint> square{{0, 0}, {16, 0}, {16, 16}, {0, 16}};
    CHECK(polygonInsertIndex(square, {8, -2}) == 1);  // near the top edge: between 0 and 1
    CHECK(polygonInsertIndex(square, {18, 8}) == 2);  // the right edge
    CHECK(polygonInsertIndex(square, {-2, 8}) == 4);  // the left edge (3 -> 0): at the end
    CHECK(polygonInsertIndex({{0, 0}, {4, 0}}, {9, 9}) == 2);
}

TEST(shape_geometry_writes_values_as_scene_files_say_them)
{
    CHECK(shapeNumber(7) == 7 && shapeNumber(7).is_number_integer());
    CHECK(shapeNumber(7.5f) == 7.5);
    CHECK(compactJson(shapePoints({{-8, 4}, {8.5f, 0}})) == "[[-8, 4], [8.5, 0]]");
}
