// Idle frames (docs/console-plan.md, C1): with the mode on, a still tree skips its frames, input and a
// running tween keep it awake, and Timers and coroutine waits wake it on the frame they would have
// acted on with the mode off.

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/timer.h"
#include "duality/nodes/tree/tween.h"
#include "tests/check.h"

namespace {

struct Counted : Node2D
{
    int processed = 0;
    uint32_t firedAt = 0; // idle_frames::frame() at the Timer's timeout or the coroutine's resume
    void process() override { processed++; }
    void onTimeout(Timer &) { firedAt = idle_frames::frame(); }
    Coroutine waitThirty()
    {
        co_await waitFrames(30);
        firedAt = idle_frames::frame();
    }
};

// One VBlank of the app loop (app.cpp): true when the frame ran.
bool vblank(SceneTree &tree, bool input = false)
{
    if (!idle_frames::beginFrame(input))
        return false;
    tree.process();
    tweens::update();
    coroutines::update();
    return true;
}

int vblanks(SceneTree &tree, int n)
{
    int ran = 0;
    for (int i = 0; i < n; i++)
        ran += vblank(tree);
    return ran;
}

} // namespace

TEST(idle_frames_still_tree_runs_twice_then_idles)
{
    idle_frames::reset();
    idle_frames::setEnabled(true);
    SceneTree tree;
    Counted n;
    tree.setRoot(n);
    CHECK(vblanks(tree, 10) == 2); // the first frame and its follow-up
    CHECK(n.processed == 2);
    CHECK(idle_frames::frame() == 10);
    idle_frames::reset();
}

TEST(idle_frames_input_wakes_for_its_frame_and_a_follow_up)
{
    idle_frames::reset();
    idle_frames::setEnabled(true);
    SceneTree tree;
    Counted n;
    tree.setRoot(n);
    vblanks(tree, 10);
    CHECK(vblank(tree, true));
    CHECK(idle_frames::step() == 9); // frames 3 to 11
    CHECK(vblank(tree));             // the follow-up
    CHECK(idle_frames::step() == 1);
    CHECK(!vblank(tree));
    idle_frames::reset();
}

TEST(idle_frames_a_running_tween_keeps_every_frame)
{
    idle_frames::reset();
    idle_frames::setEnabled(true);
    SceneTree tree;
    Counted n;
    tree.setRoot(n);
    vblanks(tree, 5);
    n.createTween().tweenProperty(n, "position", Vector2{60, 0}, 10);
    idle_frames::requestFrame(); // a script made it in a frame that ran: that frame's follow-up
    CHECK(vblanks(tree, 10) == 10);
    CHECK(vblanks(tree, 10) <= 2); // ended: the last request and a follow-up at most
    CHECK(n.position.x == 60);
    tweens::killAll();
    idle_frames::reset();
}

TEST(idle_frames_timer_fires_on_the_same_frame_with_few_frames_run)
{
    for (bool on : {false, true})
    {
        idle_frames::reset();
        idle_frames::setEnabled(on);
        SceneTree tree;
        Counted n;
        Timer t;
        t.waitTime = 1; // 60 frames
        t.oneShot = true;
        t.autostart = true;
        n.addChild(t);
        t.timeout.connect<&Counted::onTimeout>(&n);
        tree.setRoot(n);
        const int ran = vblanks(tree, 70);
        CHECK(n.firedAt == 60);
        CHECK(ran == (on ? 4 : 70)); // on: 1, its follow-up, 60, its follow-up
    }
    idle_frames::reset();
}

TEST(idle_frames_timer_counts_the_idle_frames_before_an_input_frame)
{
    idle_frames::reset();
    idle_frames::setEnabled(true);
    SceneTree tree;
    Counted n;
    Timer t;
    t.waitTime = 1;
    t.oneShot = true;
    t.autostart = true;
    n.addChild(t);
    t.timeout.connect<&Counted::onTimeout>(&n);
    tree.setRoot(n);
    vblanks(tree, 20);
    vblank(tree, true); // frame 21: counts frames 3 to 21 at once
    vblanks(tree, 49);
    CHECK(n.firedAt == 60);
    idle_frames::reset();
}

TEST(idle_frames_coroutine_wait_resumes_on_its_frame)
{
    idle_frames::reset();
    idle_frames::setEnabled(true);
    SceneTree tree;
    Counted n;
    tree.setRoot(n);
    n.waitThirty(); // started before frame 1: resumes in the 31st update (test_coroutines.cpp)
    const int ran = vblanks(tree, 40);
    CHECK(n.firedAt == 31);
    CHECK(ran == 4); // 1, its follow-up, 31, its follow-up
    idle_frames::reset();
}
