// Path2D and PathFollow2D (docs/game-features-plan.md, F4): a follower placed by progress, looping and
// clamping at the ends, facing along the path, the point-list properties, and a script-built path.

#include "duality/nodes/2d/paths/path2d.h"
#include "duality/nodes/2d/paths/path_follow2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b) { return (a - b) <= fx12(0.05) && (b - a) <= fx12(0.05); }
bool near(Vector2 a, Vector2 b) { return near(a.x, b.x) && near(a.y, b.y); }

// One frame: process, then the global transforms (where followers are placed).
void frame(SceneTree &tree)
{
    tree.process();
    tree.propagate();
}

// An L: 100 px right, then 60 px down; 160 px long.
void makeL(Path2D &path)
{
    path.addPoint({0, 0});
    path.addPoint({100, 0});
    path.addPoint({100, 60});
}

} // namespace

TEST(path_follow_is_placed_by_progress_after_process)
{
    Node root;
    Path2D path;
    path.position = {10, 20};
    makeL(path);
    PathFollow2D follow;
    root.addChild(path);
    path.addChild(follow);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(near(path.length(), 160));

    follow.progress = 130; // 30 px down the second leg
    frame(tree);
    CHECK(near(follow.position, {100, 30}));
    CHECK(near(follow.globalPosition(), {110, 50}));
    CHECK(follow.rotation == 8192); // facing down: a quarter turn clockwise
}

TEST(path_follow_loops_or_stops_at_the_ends)
{
    Node root;
    Path2D path;
    makeL(path);
    PathFollow2D follow;
    root.addChild(path);
    path.addChild(follow);
    SceneTree tree;
    tree.setRoot(root);

    follow.progress = 170; // 10 past the end: wraps to 10
    frame(tree);
    CHECK(near(follow.progress, 10) && near(follow.position, {10, 0}));
    follow.progress = -20; // wraps to 140
    frame(tree);
    CHECK(near(follow.progress, 140) && near(follow.position, {100, 40}));

    follow.loop = false;
    follow.progress = 500;
    frame(tree);
    CHECK(near(follow.progress, 160) && near(follow.position, {100, 60}));
    follow.setProgressRatio(fx12(0.5));
    frame(tree);
    CHECK(near(follow.position, {80, 0}) && near(follow.progressRatio(), fx12(0.5)));
}

TEST(path_follow_without_rotates_keeps_its_rotation)
{
    Node root;
    Path2D path;
    makeL(path);
    PathFollow2D follow;
    follow.rotates = false;
    follow.rotation = 100;
    root.addChild(path);
    path.addChild(follow);
    SceneTree tree;
    tree.setRoot(root);
    follow.progress = 130;
    frame(tree);
    CHECK(follow.rotation == 100);
}

TEST(path_point_lists_set_the_curve)
{
    Path2D path;
    const Vector2 points[] = {{0, 0}, {50, 0}};
    path.setPoints({points, 2});
    CHECK(path.pointCount() == 2 && near(path.length(), 50));
    // An out handle bows the line upwards: longer than 50, and the middle is above y = 0.
    const Vector2 outs[] = {{25, -40}};
    path.setOutHandles({outs, 1});
    CHECK(path.length() > 50);
    CHECK(path.positionAt(path.length() / 2).y < 0);
    CHECK(path.outHandles().count == 2 && path.outHandles().points[1] == (Vector2{}));

    path.clearPoints();
    CHECK(path.length() == 0 && path.positionAt(5) == (Vector2{}));
}

TEST(path_closed_adds_the_segment_back_to_the_first_point)
{
    // A 100 x 60 rectangle's three corners; closed, the fourth side comes back to the start: 320 long.
    Path2D path;
    path.addPoint({0, 0});
    path.addPoint({100, 0});
    path.addPoint({100, 60});
    CHECK(near(path.length(), 160));
    path.closed = true;
    CHECK(near(path.length(), fx12(160) + fx12(116.62))); // + the diagonal back, sqrt(100^2 + 60^2)
    CHECK(path.curve().at(path.curve().count() - 1) == (Vector2{0, 0}));
    CHECK(near(path.positionAt(path.length()), {0, 0}));
}

TEST(path_follow_outside_a_path_stays_put)
{
    Node root;
    PathFollow2D follow;
    follow.position = {7, 8};
    follow.progress = 30;
    root.addChild(follow);
    SceneTree tree;
    tree.setRoot(root);
    frame(tree);
    CHECK(follow.position == (Vector2{7, 8}) && follow.pathLength() == 0);
}
