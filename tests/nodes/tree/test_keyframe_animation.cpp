// Keyframe animations (docs/game-features-plan.md, F6): a track's value between keys, and an
// AnimationPlayer playing one: values on the frame, method keys once each, the end, loops, queue.

#include "duality/core/hash.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/tree/keyframe_animation.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/timer.h"
#include "tests/check.h"

namespace {

constexpr int32_t PX = 4096; // one pixel, raw fx12

// x moves 0 -> 60 px over frames 0 .. 60, linearly; then to 120 by frame 90 along Quad In.
const Keyframe SLIDE_KEYS[] = {
    {0, Trans::Linear, Ease::InOut, {0, 0}},
    {60, Trans::Quad, Ease::In, {60 * PX, 0}},
    {90, Trans::Linear, Ease::InOut, {120 * PX, 0}},
};
// Timer::start at frame 30.
const Keyframe START_KEYS[] = {{30, Trans::Linear, Ease::InOut, {}}};

const KeyframeTrack SLIDE_TRACKS[] = {
    {"Box", core::hashName("Node2D"), core::hashName("position"), KeyframeTrackKind::Value, PackedKind::Vector2,
     SLIDE_KEYS, 3},
    {"Box/Wait", core::hashName("Timer"), core::hashName("start"), KeyframeTrackKind::Method, PackedKind::Int,
     START_KEYS, 1},
};
const KeyframeAnimation SLIDE{"test/Slide", core::hashName("test/Slide"), 90, false, SLIDE_TRACKS, 2};
const KeyframeAnimation LOOP{"test/Loop", core::hashName("test/Loop"), 40, true, SLIDE_TRACKS, 2};

struct Listener : Node
{
    int finished = 0;
    void onFinished(AnimationPlayer &) { finished++; }
};

struct Stage
{
    KeyframeAnimationEntry slide{SLIDE}, loop{LOOP};
    Node root;
    AnimationPlayer player;
    Node2D box;
    Timer wait;
    Listener listener;
    SceneTree tree;

    Stage()
    {
        box.setName("Box");
        wait.setName("Wait");
        wait.waitTime = 100;
        player.library = "test";
        root.addChild(player);
        root.addChild(box);
        box.addChild(wait);
        player.animationFinished.connect<&Listener::onFinished>(&listener);
        tree.setRoot(root);
    }
    void frames(int n)
    {
        for (int i = 0; i < n; i++)
            tree.process();
    }
    int32_t x() const { return box.position.x.raw(); }
    // Within 1/64 px of px: a blend goes through an fx12 fraction (1/4096 steps), as tweens do.
    bool xNear(int px) const { const int32_t d = x() - px * PX; return d >= -64 && d <= 64; }
};

} // namespace

TEST(keyframe_track_samples_between_keys)
{
    const KeyframeTrack &t = SLIDE_TRACKS[0];
    CHECK(t.sample(fx12(-5)).a == 0);                   // before the first key: its value
    CHECK(t.sample(fx12(30)).a == 30 * PX);             // linear, half way
    CHECK(t.sample(fx12(75)).a == 60 * PX + 15 * PX);   // Quad In at half way: a quarter of the way
    CHECK(t.sample(fx12(200)).a == 120 * PX);           // after the last key: its value
    KeyframeTrack step = t;
    step.kind = KeyframeTrackKind::Step;
    CHECK(step.sample(fx12(59)).a == 0);
    CHECK(step.sample(fx12(60)).a == 60 * PX);
}

TEST(animation_player_plays_keyframes_and_calls_method_keys)
{
    Stage s;
    s.player.play("Slide");
    CHECK(s.player.isPlaying());
    CHECK(s.x() == 0);
    s.frames(29);
    CHECK(s.xNear(29));
    CHECK(s.wait.isStopped());
    s.frames(1); // frame 30: the method key
    CHECK(!s.wait.isStopped());
    s.wait.stop();
    s.frames(30);
    CHECK(s.xNear(60));
    CHECK(s.wait.isStopped()); // called once, not again
    s.frames(40);
    CHECK(s.xNear(120));
    CHECK(!s.player.isPlaying());
    CHECK(s.listener.finished == 1);
    CHECK(s.player.currentAnimationPosition() == fx12(90) / 60);
    CHECK(std::string(s.player.currentAnimation()) == "Slide");
}

TEST(animation_player_loops_keyframes_and_queues)
{
    Stage s;
    s.player.play("Loop");
    s.frames(45); // round once: frame 5
    CHECK(s.xNear(5));
    CHECK(s.listener.finished == 0);
    s.player.queue("Slide"); // after this round
    s.frames(35);
    CHECK(std::string(s.player.currentAnimation()) == "Slide");
    s.frames(10);
    CHECK(s.xNear(10));
}

TEST(animation_player_keyframes_pause_speed_and_advance)
{
    Stage s;
    s.player.speedScale = 2;
    s.player.play("Slide");
    s.frames(10);
    CHECK(s.xNear(20));
    s.player.pause();
    s.frames(10);
    CHECK(s.xNear(20));
    s.player.speedScale = 1;
    s.player.advance(fx12(1) / 4); // 15 frames
    CHECK(s.xNear(35));
}
