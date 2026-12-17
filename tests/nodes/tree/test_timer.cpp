// Timer (docs/game-features-plan.md, F1): one-shot and repeating waits counted in whole frames,
// autostart, pause, stop, and a handler that stops its own timer.

#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/timer.h"
#include "tests/check.h"

#include <vector>

namespace {

struct Listener : Node
{
    std::vector<int> firedAt; // frame numbers of each timeout
    int frame = 0;
    bool stopOnFire = false;
    void onTimeout(Timer &t)
    {
        firedAt.push_back(frame);
        if (stopOnFire)
            t.stop();
    }
};

// Runs `n` frames, numbering them from 1 so a timeout's frame reads as "the Nth frame".
void frames(SceneTree &tree, Listener &l, int n)
{
    for (int i = 0; i < n; i++)
    {
        l.frame++;
        tree.process();
    }
}

} // namespace

TEST(timer_one_shot_fires_once_on_the_rounded_frame)
{
    Node root;
    Timer t;
    t.waitTime = 1;
    t.oneShot = true;
    root.addChild(t);
    Listener l;
    t.timeout.connect<&Listener::onTimeout>(&l);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(t.isStopped());
    t.start();
    CHECK(t.timeLeft() == 1_fx);
    frames(tree, l, 200);
    CHECK(l.firedAt == std::vector<int>{60});
    CHECK(t.isStopped());
    CHECK(t.timeLeft() == 0_fx);
}

TEST(timer_repeats_and_waits_at_least_one_frame)
{
    Node root;
    Timer t;
    t.waitTime = 0.05_fx; // 3 frames
    root.addChild(t);
    Listener l;
    t.timeout.connect<&Listener::onTimeout>(&l);
    SceneTree tree;
    tree.setRoot(root);
    t.start();
    frames(tree, l, 9);
    CHECK((l.firedAt == std::vector<int>{3, 6, 9}));

    t.waitTime = 0; // rounds up to one frame
    t.start();
    l.firedAt.clear();
    frames(tree, l, 3);
    CHECK((l.firedAt == std::vector<int>{10, 11, 12}));
}

TEST(timer_autostart_pause_and_stop)
{
    Node root;
    Timer t;
    t.waitTime = 0.1_fx; // 6 frames
    t.autostart = true;
    root.addChild(t);
    Listener l;
    t.timeout.connect<&Listener::onTimeout>(&l);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(!t.isStopped()); // started on entering the tree

    frames(tree, l, 2);
    t.paused = true;
    frames(tree, l, 10); // held at 4 frames left
    CHECK(l.firedAt.empty());
    t.paused = false;
    frames(tree, l, 4);
    CHECK(l.firedAt == std::vector<int>{16});

    t.stop();
    frames(tree, l, 20);
    CHECK(l.firedAt.size() == 1);
}

TEST(timer_handler_can_stop_a_repeating_timer)
{
    Node root;
    Timer t;
    t.waitTime = 0.05_fx;
    root.addChild(t);
    Listener l;
    l.stopOnFire = true;
    t.timeout.connect<&Listener::onTimeout>(&l);
    SceneTree tree;
    tree.setRoot(root);
    t.start();
    frames(tree, l, 20);
    CHECK(l.firedAt == std::vector<int>{3});
    CHECK(t.isStopped());
}
