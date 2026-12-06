// Tweens (step 8d, docs/learning/transitions.html section 8): easing curves, steps in
// sequence and in parallel, loops, callbacks and methods, owners and targets.

#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"
#include "tests/check.h"

#include <initializer_list>
#include <vector>

namespace {

// A node with a method and a callback for tweens to call (unregistered: fine).
struct Counter : Node2D
{
    int calls = 0;
    std::vector<int> levels;
    void hit() { calls++; }
    void setLevel(int level) { levels.push_back(level); }
    void stop() { if (self) self->kill(); }
    Tween *self = nullptr;
};

// Each frame: tweens advance after process().
void frames(int n)
{
    for (int i = 0; i < n; i++)
        tweens::update();
}

fx12 x(const Node2D &n) { return n.position.x; }

} // namespace

TEST(tween_curves_start_at_0_and_end_at_1)
{
    for (Trans tr : {Trans::Linear, Trans::Sine, Trans::Quad, Trans::Cubic, Trans::Back, Trans::Bounce, Trans::Elastic})
        for (Ease e : {Ease::In, Ease::Out, Ease::InOut, Ease::OutIn})
        {
            CHECK(easeValue(tr, e, 0_fx) == 0_fx);
            CHECK(easeValue(tr, e, 1_fx) == 1_fx);
        }
    CHECK(easeValue(Trans::Linear, Ease::InOut, 0.25_fx) == 0.25_fx);
    CHECK(easeValue(Trans::Quad, Ease::In, 0.5_fx) == 0.25_fx);
    CHECK(easeValue(Trans::Quad, Ease::Out, 0.5_fx) == 0.75_fx);
    CHECK(easeValue(Trans::Cubic, Ease::InOut, 0.5_fx) == 0.5_fx);
    CHECK(easeValue(Trans::Back, Ease::In, 0.2_fx) < 0_fx);     // pulls back first
    CHECK(easeValue(Trans::Back, Ease::Out, 0.8_fx) > 1_fx);    // overshoots
    CHECK(easeValue(Trans::Bounce, Ease::Out, 0.4_fx) < easeValue(Trans::Bounce, Ease::Out, 0.36_fx)); // after the first bounce
    bool overshoots = false;
    for (int i = 1; i < 64; i++)
        overshoots |= easeValue(Trans::Elastic, Ease::Out, fx12::fromRaw(i * 64)) > 1_fx;
    CHECK(overshoots);
    CHECK(easeValue(Trans::Sine, Ease::In, 0.5_fx) > 0.28_fx && easeValue(Trans::Sine, Ease::In, 0.5_fx) < 0.30_fx); // 1 - cos(45 deg)
}

TEST(tween_property_moves_over_its_frames)
{
    tweens::killAll();
    Node2D logo;
    logo.position = Vector2{0, 10};
    Tween &t = logo.createTween();
    t.tweenProperty(logo, "position", Vector2{100, 10}, 4); // linear (Godot's default)
    std::vector<fx12> xs;
    for (int i = 0; i < 4; i++)
    {
        frames(1);
        xs.push_back(x(logo));
    }
    CHECK((xs == std::vector<fx12>{25_fx, 50_fx, 75_fx, 100_fx}));
    CHECK(tweens::running() == 0 && tweens::stepsUsed() == 0); // finished: its slot is free
}

TEST(tween_steps_run_in_order_from_where_the_property_is)
{
    tweens::killAll();
    Node2D a;
    Counter c;
    int finished = 0;
    struct Listener : Node
    {
        int *count;
        void done(Tween &) { (*count)++; }
    } listener;
    listener.count = &finished;

    Tween &t = c.createTween();
    t.tweenProperty(a, "position", Vector2{10, 0}, 2);
    t.tweenCallback<&Counter::hit>(&c); // takes no time: in the frame the first step ends
    t.tweenInterval(2);
    t.tweenProperty(a, "position", Vector2{10, 40}, 2); // starts at (10, 0)
    t.finished.connect<&Listener::done>(&listener);

    frames(2);
    CHECK(a.position == (Vector2{10, 0}) && c.calls == 1);
    frames(2); // the interval
    CHECK(a.position == (Vector2{10, 0}));
    frames(1);
    CHECK(a.position == (Vector2{10, 20}));
    CHECK(finished == 0);
    frames(1);
    CHECK(a.position == (Vector2{10, 40}) && finished == 1 && !t.isRunning());
}

TEST(tween_parallel_steps_run_together)
{
    tweens::killAll();
    Node2D a, b;
    Tween &t = a.createTween();
    t.tweenProperty(a, "position", Vector2{8, 0}, 2);
    t.parallel().tweenProperty(b, "position", Vector2{0, 4}, 4); // the group lasts 4 frames
    t.tweenProperty(a, "position", Vector2{0, 0}, 1);
    frames(2);
    CHECK(a.position == (Vector2{8, 0}) && b.position == (Vector2{0, 2}));
    frames(2);
    CHECK(a.position == (Vector2{8, 0}) && b.position == (Vector2{0, 4})); // a waits for b
    frames(1);
    CHECK(a.position == (Vector2{0, 0}));

    Tween &all = a.createTween().setParallel();
    all.tweenProperty(a, "position", Vector2{2, 0}, 2);
    all.tweenProperty(b, "position", Vector2{0, 0}, 2);
    frames(1);
    CHECK(a.position == (Vector2{1, 0}) && b.position == (Vector2{0, 2}));
    tweens::killAll();
}

TEST(tween_types_curves_and_loops)
{
    tweens::killAll();
    Label label;
    Sprite2D sprite;
    AudioStreamPlayer player;
    label.setColor(Color::rgb(0, 0, 0));
    Tween &t = label.createTween().setParallel();
    t.tweenProperty(label, "color", Color::rgb(30, 10, 2), 2);     // each channel on its own
    t.tweenProperty(sprite, "frame", 6, 2);
    t.tweenProperty(player, "volume", 0.5_fx, 2).setTrans(Trans::Quad).setEase(Ease::In);
    t.tweenProperty(label, "visible", false, 2);                    // at the end of the step
    frames(1);
    CHECK(label.color() == Color::rgb(15, 5, 1) && sprite.frame == 3);
    CHECK(player.volume == 1_fx - 0.5_fx * 0.25_fx); // 1 -> 0.5 with t^2 at t = 0.5
    CHECK(label.visible);
    frames(1);
    CHECK(label.color() == Color::rgb(30, 10, 2) && sprite.frame == 6 && player.volume == 0.5_fx && !label.visible);

    Counter c;
    Tween &blink = c.createTween().setLoops(3);
    blink.tweenProperty(c, "visible", false, 1);
    blink.tweenProperty(c, "visible", true, 1);
    blink.tweenCallback<&Counter::hit>(&c);
    frames(5);
    CHECK(c.calls == 2 && blink.isRunning());
    frames(1);
    CHECK(c.calls == 3 && !blink.isRunning() && c.visible);
}

TEST(tween_method_and_kill_from_a_callback)
{
    tweens::killAll();
    Counter c;
    SceneTree tree;
    tree.createTween().tweenMethod<&Counter::setLevel>(&c, 0, 10, 5); // owned by no node
    frames(5);
    CHECK((c.levels == std::vector<int>{2, 4, 6, 8, 10}));

    Tween &forever = c.createTween().setLoops();
    c.self = &forever;
    forever.tweenInterval(2);
    forever.tweenCallback<&Counter::stop>(&c); // kills its own tween
    frames(2);
    CHECK(!forever.isRunning() && tweens::running() == 0 && tweens::stepsUsed() == 0);
}

TEST(tween_freed_target_drops_its_steps_and_owner_leaving_stops_it)
{
    tweens::killAll();
    Node2D owner;
    Counter keep;
    Tween *t = nullptr;
    {
        Node2D gone;
        t = &owner.createTween().setParallel();
        t->tweenProperty(gone, "position", Vector2{4, 0}, 4);
        t->tweenProperty(keep, "position", Vector2{4, 0}, 4);
        frames(1);
    } // `gone` destroyed mid-tween: no step may write to it
    frames(3);
    CHECK(keep.position == (Vector2{4, 0}) && !t->isRunning());
    CHECK(tweens::stepsUsed() == 0);

    // The owner leaves the tree: its tween stops, without `finished`.
    SceneTree tree;
    Node2D root;
    Node2D child;
    root.addChild(child);
    tree.setRoot(root);
    Tween &u = child.createTween();
    u.tweenProperty(keep, "position", Vector2{0, 0}, 10);
    frames(1);
    const Vector2 at = keep.position;
    CHECK(at.x < 4_fx && at.x > 3_fx);
    root.removeChild(child);
    CHECK(!u.isRunning() && tweens::running() == 0);
    frames(1);
    CHECK(keep.position == at); // stopped where it was
    tree.unload();
}

TEST(tween_mistakes_are_named)
{
    tweens::killAll();
    Node2D n;
    Tween &t = n.createTween();
    CHECK_PANICS(t.tweenProperty(n, "positon", Vector2{1, 1}, 4)); // misspelt
    CHECK_PANICS(t.tweenProperty(n, "position", 1_fx, 4));      // a Vector2 property
    CHECK_PANICS(t.tweenInterval(-1));
    t.kill();
    Tween &empty = n.createTween();
    CHECK_PANICS(frames(1)); // a tween with no steps
    empty.kill();
    Tween &spin = n.createTween().setLoops();
    spin.tweenCallback<&Node2D::queueFree>(&n); // forever, and taking no time
    CHECK_PANICS(frames(1));
    tweens::killAll();
}
