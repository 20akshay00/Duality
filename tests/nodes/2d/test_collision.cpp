// Tests for collision (step 4c): shape maths in fixed point, the overlap pass's
// enter/exit events, layers and masks, leaving the tree, and a scene-file
// connection from an area's signal to its own handler.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {
std::string events; // "a+b " = a.areaEntered(b), "a-b " = a.areaExited(b)
} // namespace

// An area that logs what its signals report (connected in code or in a scene file).
class Probe : public Area2D
{
    DL_NODE(Probe, Area2D)

public:
    Node *removeOnEnter = nullptr; // for changes made by a handler

    void onEnter(Area2D &other)
    {
        events += std::string(name()) + "+" + other.name() + " ";
        if (removeOnEnter)
        {
            removeOnEnter->removeFromParent();
            removeOnEnter = nullptr;
        }
    }
    void onExit(Area2D &other) { events += std::string(name()) + "-" + other.name() + " "; }

    void listen()
    {
        areaEntered.connect<&Probe::onEnter>(this);
        areaExited.connect<&Probe::onExit>(this);
    }
};

DL_TYPE(Probe, DL_METHOD(onEnter), DL_METHOD(onExit));

namespace {

void frame(SceneTree &tree)
{
    tree.propagate();
    tree.physics().update();
}

Probe &probe(Probe &p, const char *name, Vector2 at, int layer, int mask)
{
    p.setName(name);
    p.position = at;
    p.layer = layer;
    p.mask = mask;
    p.listen();
    return p;
}

} // namespace

// --- Shapes ----------------------------------------------------------------------------------

// Two areas under a root in a tree: overlaps() uses global positions, which
// propagate() computes.
struct Pair
{
    SceneTree tree;
    Node2D root;
    Area2D a, b;
    Pair()
    {
        root.addChild(a);
        root.addChild(b);
        tree.setRoot(root);
    }
    ~Pair() { tree.unload(); }
    bool overlap()
    {
        tree.propagate();
        return a.overlaps(b);
    }
};

TEST(collision_shapes_overlap_in_fixed_point)
{
    Pair pair;
    Area2D &a = pair.a, &b = pair.b;
    auto overlaps = [&](Area2D &, Area2D &) { return pair.overlap(); };
    a.radius = 8;
    b.radius = 8;
    b.position = {15.99_fx, 0};
    CHECK(overlaps(a, b));
    b.position = {16, 0}; // touching: not overlapping
    CHECK(!overlaps(a, b));
    b.position = {11, 11}; // distance 15.56
    CHECK(overlaps(a, b));

    // Rectangles: half sizes add up per axis.
    a.shape = b.shape = CollisionShape::Rect;
    a.halfSize = {10, 2};
    b.halfSize = {4, 4};
    b.position = {13.9_fx, 5.9_fx};
    CHECK(overlaps(a, b));
    b.position = {14, 0};
    CHECK(!overlaps(a, b));

    // Circle and rectangle: near a corner the circle's roundness matters.
    a.shape = CollisionShape::Circle;
    a.radius = 5;
    b.halfSize = {10, 10};
    b.position = {13, 13}; // corner at (3, 3): distance 4.24 from a's centre
    CHECK(overlaps(a, b));
    b.position = {14, 14}; // corner at (4, 4): 5.66
    CHECK(!overlaps(a, b));
    CHECK(b.overlaps(a) == a.overlaps(b));
}

TEST(collision_far_apart_does_not_overflow)
{
    // 400 px apart: the squared distance in fx12 needs 41 bits (UBSan would trap
    // a 32-bit overflow in this build).
    Pair pair;
    pair.a.radius = 300;
    pair.b.radius = 101;
    pair.b.position = {400, 0};
    CHECK(pair.overlap());
    pair.b.radius = 100;
    CHECK(!pair.overlap());
}

TEST(circles_follow_scale_and_ignore_rotation)
{
    SceneTree tree;
    Node2D root;
    Node2D scaled;
    scaled.scale = {2, -2}; // a flip doesn't shrink anything
    Area2D a, b;
    a.radius = 4;           // 8 after the parent's scale
    b.radius = 1;
    b.position = {8.5_fx, 0};
    root.addChild(scaled);
    scaled.addChild(a);
    root.addChild(b);
    tree.setRoot(root);
    tree.physics().update();
    CHECK(a.worldShape().radius == 8);
    CHECK(a.overlaps(b));
    scaled.rotation = 8192; // 90 degrees: a circle turned is the same circle
    tree.propagate();
    CHECK(a.overlaps(b));
    tree.unload();
}

// --- The overlap pass ---------------------------------------------------------------------------

TEST(overlap_pass_reports_enter_and_exit_once)
{
    events.clear();
    SceneTree tree;
    Node2D root;
    Probe a, b;
    probe(a, "a", {0, 0}, 1, 2); // detects layer 2
    probe(b, "b", {100, 0}, 2, 0); // detects nothing
    root.addChild(a);
    root.addChild(b);
    tree.setRoot(root);

    frame(tree);
    CHECK(events.empty());
    b.position = {10, 0};
    frame(tree);
    CHECK(events == "a+b "); // b's mask is 0: b isn't told
    frame(tree);
    CHECK(events == "a+b "); // still overlapping: nothing new
    CHECK(tree.physics().overlapCount() == 1);
    CHECK(tree.physics().isOverlapping(b));
    b.position = {100, 0};
    frame(tree);
    CHECK(events == "a+b a-b ");
    tree.unload();
}

TEST(overlap_pass_order_and_mutual_detection)
{
    events.clear();
    SceneTree tree;
    Node2D root;
    Probe a, b, c;
    probe(a, "a", {0, 0}, 1, 1); // all on layer 1, all detecting layer 1
    probe(b, "b", {5, 0}, 1, 1);
    probe(c, "c", {0, 5}, 1, 1);
    root.addChild(a);
    root.addChild(b);
    root.addChild(c);
    tree.setRoot(root);
    frame(tree);
    // Every ordered pair, by the order they entered the tree (same on DS and PC).
    CHECK(events == "a+b a+c b+a b+c c+a c+b ");
    tree.unload();
}

TEST(leaving_the_tree_ends_overlaps_at_once)
{
    events.clear();
    SceneTree tree;
    Node2D root;
    Probe a, b;
    probe(a, "a", {0, 0}, 1, 1);
    probe(b, "b", {5, 0}, 1, 1);
    root.addChild(a);
    root.addChild(b);
    tree.setRoot(root);
    frame(tree);
    events.clear();

    b.removeFromParent(); // a is told now; b (leaving) isn't
    CHECK(events == "a-b ");
    CHECK(tree.physics().overlapCount() == 0);
    frame(tree);
    CHECK(events == "a-b ");

    root.addChild(b); // back: a new pair, reported by the next pass
    frame(tree);
    CHECK(events == "a-b a+b b+a ");
    tree.unload();
}

TEST(a_handler_removing_an_area_mid_pass_is_safe)
{
    events.clear();
    SceneTree tree;
    Node2D root;
    Probe a, b, c;
    probe(a, "a", {0, 0}, 1, 1);
    probe(b, "b", {5, 0}, 1, 1);
    probe(c, "c", {100, 0}, 1, 1);
    root.addChild(a);
    root.addChild(b);
    root.addChild(c);
    tree.setRoot(root);
    a.removeOnEnter = &b; // a's handler takes b out of the tree
    frame(tree);
    // a+b fires; b leaves (a is told at once); b+a is skipped: b is gone.
    CHECK(events == "a+b a-b ");
    CHECK(tree.physics().overlapCount() == 0);
    tree.unload();
}

TEST(queue_free_ends_overlaps_at_the_end_of_the_frame)
{
    events.clear();
    SceneTree tree;
    Node2D root;
    Probe a, b;
    probe(a, "a", {0, 0}, 1, 1);
    probe(b, "b", {5, 0}, 2, 0);
    root.addChild(a);
    root.addChild(b);
    tree.setRoot(root);
    a.mask = 2;
    frame(tree);
    b.queueFree();
    frame(tree); // still there this frame: nothing new
    CHECK(events == "a+b ");
    tree.applyFrees();
    CHECK(events == "a+b a-b ");
    tree.unload();
}

// --- From a scene file ----------------------------------------------------------------------------

TEST(area_signal_connected_in_a_scene_file)
{
    const char *json = R"({ "nodes": [
        { "name": "root", "type": "Node2D" },
        { "name": "fruit", "type": "Probe", "parent": ".",
          "props": { "shape": "Circle", "radius": 7, "layer": 2, "mask": 1 } },
        { "name": "paddle", "type": "Probe", "parent": ".",
          "props": { "shape": "Rect", "halfSize": [24, 4], "layer": 1, "position": [0, 30] } } ],
      "connections": [ { "from": "fruit", "signal": "areaEntered", "to": "fruit", "method": "onEnter" } ] })";
    ConvertResult r = convertScene(json);
    CHECK(r.ok());
    SceneData data{"collision_scene", r.bytes.data(), uint32_t(r.bytes.size())};

    events.clear();
    SceneTree tree;
    tree.loadScene(data);
    Node2D *fruit = tree.root()->getNode<Node2D>("fruit");
    frame(tree);
    CHECK(events.empty());
    fruit->position = {20, 24}; // reaches the paddle's top edge (y 26) with its radius 7
    frame(tree);
    CHECK(events == "fruit+paddle ");
    tree.unload();
}

// The pass sweeps along x instead of testing every pair: it must find exactly the pairs the
// brute-force walk finds (every detector against every object: layer and mask, box, overlaps()),
// and report them in the same order. Shapes on a 4 px grid, so many touch; some turned; one world
// boundary; 40 frames of moves, with objects leaving and coming back.
TEST(overlap_pass_matches_every_pair_tested)
{
    constexpr int N = 24;
    events.clear();
    SceneTree tree;
    Node2D root;
    Probe probes[N];
    char names[N][4];
    uint32_t seed = 12345;
    auto next = [&](int n) {
        seed = seed * 1103515245u + 12345u;
        return int((seed >> 16) % uint32_t(n));
    };
    auto place = [&](Probe &p) {
        p.position = {next(24) * 4, next(16) * 4};
        p.rotation = next(4) == 0 ? next(32768) : 0; // binary radians
    };
    for (int i = 0; i < N; i++)
    {
        names[i][0] = char('a' + i), names[i][1] = 0;
        Probe &p = probe(probes[i], names[i], {0, 0}, 1 << next(3), next(8));
        switch (i == 5 ? 5 : next(4))
        {
        case 0: p.shape = CollisionShape::Circle; p.radius = 2 + next(4) * 2; break;
        case 1: p.shape = CollisionShape::Rect; p.halfSize = {2 + next(4) * 2, 2 + next(4) * 2}; break;
        case 2: p.shape = CollisionShape::Capsule; p.radius = 4; p.height = 16; break;
        case 3: p.shape = CollisionShape::Rect; p.halfSize = {4, 12}; break;
        default: p.shape = CollisionShape::WorldBoundary; break; // a floor
        }
        place(p);
        root.addChild(p);
    }
    tree.setRoot(root);

    int rank[N]; // registration order: a probe added again comes last
    for (int i = 0; i < N; i++)
        rank[i] = i;
    int nextRank = N;
    auto before = [&](const std::pair<int, int> &x, const std::pair<int, int> &y) {
        return rank[x.first] != rank[y.first] ? rank[x.first] < rank[y.first] : rank[x.second] < rank[y.second];
    };
    // The pass's box test before the exact one (overlaps() alone reports some shapes grown by a
    // radius as overlapping a little past a corner; docs/perf-plan.md, pass 3).
    auto boxesApart = [](const Probe &a, const Probe &b) {
        if (a.shape == CollisionShape::WorldBoundary || b.shape == CollisionShape::WorldBoundary)
            return false;
        const Vector2 d = a.worldShape().centre - b.worldShape().centre;
        const Vector2 reach = CollisionObject2D::boundsHalf(a.worldShape(), a.shape) +
                              CollisionObject2D::boundsHalf(b.worldShape(), b.shape);
        return abs(d.x) > reach.x || abs(d.y) > reach.y;
    };
    std::vector<std::pair<int, int>> current; // the expected pairs, by registration order
    for (int f = 0; f < 40; f++)
    {
        frame(tree);
        std::vector<std::pair<int, int>> now;
        for (int a = 0; a < N; a++)
            for (int b = 0; b < N; b++)
                if (a != b && probes[a].isInsideTree() && probes[b].isInsideTree() &&
                    (probes[a].mask & probes[b].layer) && !boxesApart(probes[a], probes[b]) &&
                    probes[a].overlaps(probes[b]))
                    now.push_back({a, b});
        std::sort(now.begin(), now.end(), before);
        // Ended pairs, then began ones, each in registration order.
        std::string expected;
        for (const auto &p : current)
            if (std::find(now.begin(), now.end(), p) == now.end())
                expected += std::string(names[p.first]) + "-" + names[p.second] + " ";
        for (const auto &p : now)
            if (std::find(current.begin(), current.end(), p) == current.end())
                expected += std::string(names[p.first]) + "+" + names[p.second] + " ";
        CHECK(events == expected);
        if (events != expected)
            break;
        CHECK(tree.physics().overlapCount() == int(now.size()));
        current = now;
        events.clear();

        for (int k = 0; k < 6; k++)
            place(probes[next(N)]);
        const int changed = next(N);
        Probe &leaving = probes[changed];
        if (leaving.isInsideTree() && &leaving != &probes[5])
        {
            leaving.removeFromParent(); // its pairs end now, told at once
            for (auto it = current.begin(); it != current.end();)
                it = (&probes[it->first] == &leaving || &probes[it->second] == &leaving) ? current.erase(it) : it + 1;
            events.clear();
        }
        else if (!leaving.isInsideTree())
        {
            root.addChild(leaving);
            rank[changed] = nextRank++;
        }
    }
    CHECK(current.size() > 10); // the scene keeps plenty of pairs
    tree.unload();
}
