// Path3D and PathFollow3D (docs/game-features-plan.md, F4): a follower placed by progress, facing along
// the path with forward (-z), wrapping with loop, and keeping its rotation where the path runs along up.

#include "duality/core/math/linalg/basis.h"
#include "duality/nodes/3d/paths/path3d.h"
#include "duality/nodes/3d/paths/path_follow3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b) { return (a - b) <= fx12(0.02) && (b - a) <= fx12(0.02); }
bool near(Vector3 a, Vector3 b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); }

void frame(SceneTree &tree)
{
    tree.process();
    tree.propagate();
}

// Forward of a node's rotation: its -z axis.
Vector3 forwardOf(const Node3D &node) { return -(Basis::fromEuler(node.rotation).z); }

} // namespace

TEST(path3d_follow_is_placed_and_faces_along_the_path)
{
    // 4 units along +x, then 3 up (+y): 7 long.
    Node root;
    Path3D path;
    path.addPoint({0, 0, 0});
    path.addPoint({4, 0, 0});
    path.addPoint({4, 3, 0});
    PathFollow3D follow;
    root.addChild(path);
    path.addChild(follow);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(near(path.length(), 7));

    follow.progress = 2;
    frame(tree);
    CHECK(near(follow.position, {2, 0, 0}));
    CHECK(near(forwardOf(follow), {1, 0, 0})); // facing +x

    // The second leg runs straight along up: the rotation stays as it was.
    const EulerAngles before = follow.rotation;
    follow.progress = 5;
    frame(tree);
    CHECK(near(follow.position, {4, 1, 0}));
    CHECK(follow.rotation == before);

    follow.progress = 9; // 2 past the end: wraps to 2
    frame(tree);
    CHECK(near(follow.progress, 2));
}

TEST(path3d_follow_turns_to_a_sideways_up)
{
    // A path along -z with up leaning +x: forward -z, the follower's up +x.
    Node root;
    Path3D path;
    path.addPoint({0, 0, 0});
    path.addPoint({0, 0, -10});
    PathFollow3D follow;
    follow.up = {1, 0, 0};
    root.addChild(path);
    path.addChild(follow);
    SceneTree tree;
    tree.setRoot(root);
    follow.progress = 3;
    frame(tree);
    CHECK(near(follow.position, {0, 0, -3}));
    CHECK(near(forwardOf(follow), {0, 0, -1}));
    CHECK(near(Basis::fromEuler(follow.rotation).y, {1, 0, 0}));
}
