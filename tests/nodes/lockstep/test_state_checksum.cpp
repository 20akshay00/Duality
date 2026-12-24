// Tests for nodes/lockstep/state_checksum.h, and C3a step 2 (docs/console-plan.md): two "consoles"
// in one process, each with its own tree and its own Random::game(), run the same inputs D frames
// late, as lockstep does, and must keep equal checksums. No radio.

#include "duality/core/input/input.h"
#include "duality/core/random.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/lockstep/state_checksum.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <utility>

// A small game: walks with the d-pad, and on A rolls a die from Random::game() into a field.
class LockstepWalker : public Node2D
{
    DL_NODE(LockstepWalker, Node2D)

public:
    int rolled = 0;  // registered: game state the checksum covers
    fx12 speed = 1.0_fx;
    int unsynced = 0; // a plain member: not covered

    void process() override
    {
        position.x += speed * input::axis("ui_left", "ui_right");
        position.y += speed * input::axis("ui_up", "ui_down");
        if (input::pressed("ui_accept"))
            rolled += Random::game().range(1, 7);
    }
};

DL_TYPE(LockstepWalker, DL_FIELD(rolled), DL_FIELD(speed));

namespace {

constexpr int INPUT_DELAY = 3; // D: input read on frame N is used on frame N + D

// One console: its tree, two players' walkers, and its own copy of the game's generator.
struct Console
{
    SceneTree tree;
    Node2D root;
    LockstepWalker first, second;
    Random gameRandom{1234}; // the start message's seed: the same on every console

    Console()
    {
        second.position = Vector2(40.0_fx, 0.0_fx);
        root.addChild(first);
        root.addChild(second);
        tree.setRoot(root);
    }

    // One frame of game logic, with this console's generator as Random::game().
    void step()
    {
        std::swap(Random::game(), gameRandom);
        tree.process();
        tree.propagate();
        std::swap(Random::game(), gameRandom);
    }

    uint32_t checksum() const { return lockstep::stateChecksum(root, gameRandom); }
};

// The buttons pressed on frame `frame` of a made-up play: walks, turns, and presses A now and then.
uint32_t recordedButtons(int frame)
{
    uint32_t buttons = 0;
    if (frame % 90 < 50)
        buttons |= uint32_t(input::Button::Right);
    else
        buttons |= uint32_t(input::Button::Down);
    if (frame % 37 < 3)
        buttons |= uint32_t(input::Button::A);
    return buttons;
}

// The input every console uses on `frame`: what was read D frames earlier (nothing before that).
void applyDelayedInput(int frame)
{
    input::RawInput raw;
    raw.buttons = frame >= INPUT_DELAY ? recordedButtons(frame - INPUT_DELAY) : 0;
    input::update(raw);
}

// Runs both consoles for `frames` frames; `disturb(frame, a, b)` may change one before its checksum.
// Returns the first frame whose checksums differ, or -1.
template <class Disturb>
int firstMismatch(Console &a, Console &b, int frames, Disturb disturb)
{
    for (int frame = 0; frame < frames; frame++)
    {
        applyDelayedInput(frame);
        a.step();
        b.step();
        disturb(frame, a, b);
        if (a.checksum() != b.checksum())
            return frame;
    }
    return -1;
}

void noDisturbance(int, Console &, Console &) {}

} // namespace

TEST(lockstep_consoles_on_the_same_delayed_inputs_keep_equal_checksums)
{
    Console a, b;
    const uint32_t start = a.checksum();
    CHECK(firstMismatch(a, b, 600, noDisturbance) == -1);
    // The play did change the state: walked, and rolled the die from the game's generator.
    CHECK(a.checksum() != start);
    CHECK(a.first.rolled > 0);
    CHECK(a.first.position == b.first.position);
}

TEST(lockstep_checksum_finds_an_extra_draw_from_the_games_generator)
{
    // Cosmetic code that draws from Random::game() on one console only: nothing differs on screen
    // yet, but the next roll will.
    Console a, b;
    const int mismatch = firstMismatch(a, b, 600, [](int frame, Console &, Console &b) {
        if (frame == 200)
            b.gameRandom.next();
    });
    CHECK(mismatch == 200);
}

TEST(lockstep_checksum_finds_a_position_one_step_off)
{
    Console a, b;
    const int mismatch = firstMismatch(a, b, 600, [](int frame, Console &, Console &b) {
        if (frame == 300)
            b.second.position.x += fx12::fromRaw(1); // 1/4096 of a pixel
    });
    CHECK(mismatch == 300);
}

TEST(lockstep_checksum_covers_registered_fields_and_the_tree_shape)
{
    Console a;
    const uint32_t start = a.checksum();

    a.first.rolled++; // a script's registered field
    CHECK(a.checksum() != start);
    a.first.rolled--;
    CHECK(a.checksum() == start);

    a.first.unsynced++; // a plain member: not covered
    CHECK(a.checksum() == start);

    a.first.rotation += 1; // an inherited property (Node2D)
    CHECK(a.checksum() != start);
    a.first.rotation -= 1;

    Node2D extra; // one more node
    a.root.addChild(extra);
    CHECK(a.checksum() != start);
    a.root.removeChild(extra);
    CHECK(a.checksum() == start);
}

TEST(lockstep_checksum_skips_local_views)
{
    // Each console's camera follows its own player: different by design.
    Console a, b;
    Node2D cameraA, cameraB, hudA;
    cameraA.position = a.first.position;
    cameraB.position = b.second.position;
    a.root.addChild(cameraA);
    b.root.addChild(cameraB);
    CHECK(a.checksum() != b.checksum()); // unmarked: the game would stop

    cameraA.addToGroup(lockstep::LOCAL_VIEW_GROUP);
    cameraB.addToGroup(lockstep::LOCAL_VIEW_GROUP);
    CHECK(a.checksum() == b.checksum());

    // Under a local view, everything is skipped, and one console may show more of them.
    hudA.addToGroup(lockstep::LOCAL_VIEW_GROUP);
    a.root.addChild(hudA);
    CHECK(a.checksum() == b.checksum());

    a.root.removeChild(hudA);
    a.root.removeChild(cameraA);
    b.root.removeChild(cameraB);
}