// Tests for core/input: edges and drag tracking derived from raw state.

#include "duality/core/input/input.h"
#include "tests/check.h"

#include <cstdio>

using input::Button;

namespace {
input::RawInput buttons(uint32_t bits) { input::RawInput raw; raw.buttons = bits; return raw; }
input::RawInput touchAt(int x, int y)
{
    input::RawInput raw;
    raw.touching = true;
    raw.touchX = x;
    raw.touchY = y;
    return raw;
}
} // namespace

TEST(button_edges_last_exactly_one_frame)
{
    input::update({}); // start from "nothing held" (input state is global)
    uint32_t a = uint32_t(Button::A);

    input::update(buttons(a));
    CHECK(input::pressed(Button::A) && input::held(Button::A) && !input::released(Button::A));

    input::update(buttons(a));
    CHECK(!input::pressed(Button::A) && input::held(Button::A));

    input::update({});
    CHECK(input::released(Button::A) && !input::held(Button::A));

    input::update({});
    CHECK(!input::released(Button::A));
}

TEST(touch_tracks_drag_from_where_it_started)
{
    input::update({});
    input::update(touchAt(100, 50));
    CHECK(input::touch().pressed);
    CHECK(input::touch().startX == 100 && input::touch().startY == 50);

    input::update(touchAt(130, 40));
    CHECK(!input::touch().pressed && input::touch().held);
    CHECK(input::touch().dragX() == 30 && input::touch().dragY() == -10);

    input::update({});
    CHECK(input::touch().released && !input::touch().held);
    CHECK(input::touch().x == 130); // last position is kept after release
}

// --- Actions (step 8e) ----------------------------------------------------------

TEST(builtin_actions_follow_their_buttons)
{
    input::resetActions();
    input::update({});
    input::update(buttons(uint32_t(Button::Start)));
    CHECK(input::pressed("ui_accept") && input::held("ui_accept"));
    CHECK(!input::pressed("ui_cancel"));
    input::update(buttons(uint32_t(Button::Start) | uint32_t(Button::A))); // a second button: no new press
    CHECK(!input::pressed("ui_accept") && input::held("ui_accept"));
    input::update(buttons(uint32_t(Button::A))); // one still down: not released
    CHECK(!input::released("ui_accept") && input::held("ui_accept"));
    input::update({});
    CHECK(input::released("ui_accept") && !input::held("ui_accept"));
    input::update(buttons(uint32_t(Button::Down)));
    CHECK(input::pressed("ui_down") && !input::pressed("ui_up"));
}

TEST(bind_adds_and_remaps_actions)
{
    input::resetActions();
    CHECK(!input::hasAction("jump"));
    CHECK_PANICS(input::pressed("jump"));
    input::bind("jump", {Button::A, Button::Up});
    CHECK(input::buttons("jump") == (uint32_t(Button::A) | uint32_t(Button::Up)));
    input::update({});
    input::update(buttons(uint32_t(Button::Up)));
    CHECK(input::pressed("jump"));

    input::bind("ui_accept", {Button::X}); // a built-in one, rebound
    input::update({});
    input::update(buttons(uint32_t(Button::A)));
    CHECK(!input::pressed("ui_accept"));
    input::update(buttons(uint32_t(Button::X)));
    CHECK(input::pressed("ui_accept"));

    const char *runtimeName = "jump";
    CHECK(input::held(input::Action::named(runtimeName)) == false); // A released, X isn't jump
    input::resetActions();
    CHECK(!input::hasAction("jump") && input::buttons("ui_accept") == (uint32_t(Button::A) | uint32_t(Button::Start)));
}

TEST(muted_input_hides_actions)
{
    input::resetActions();
    input::update({});
    input::setMuted(true);
    input::update(buttons(uint32_t(Button::A)));
    CHECK(!input::pressed("ui_accept") && !input::held("ui_accept"));
    input::setMuted(false);
    input::update(buttons(uint32_t(Button::A))); // held through the mute: not pressed again
    CHECK(input::held("ui_accept") && !input::pressed("ui_accept"));
    input::update({});
}

TEST(full_action_table_panics)
{
    input::resetActions();
    static char names[40][8];
    CHECK_PANICS(for (int i = 0; i < 40; i++) {
        std::snprintf(names[i], sizeof names[i], "a%d", i);
        input::bind(input::Action::named(names[i]), 1u);
    });
    input::resetActions();
}

TEST(lid_edges_last_one_frame_and_ignore_muting)
{
    input::update({});
    input::RawInput closed;
    closed.lidClosed = true;
    input::setMuted(true); // a transition's "out" doesn't hide the lid
    input::update(closed);
    CHECK(input::lidClosed() && input::lidJustClosed() && !input::lidJustOpened());
    input::update(closed);
    CHECK(input::lidClosed() && !input::lidJustClosed());
    input::update({});
    CHECK(!input::lidClosed() && input::lidJustOpened());
    input::update({});
    CHECK(!input::lidJustOpened());
    input::setMuted(false);
}

TEST(power_button_edge_lasts_one_frame_and_ignores_muting)
{
    input::update({});
    input::RawInput pressed;
    pressed.powerPressed = true; // the platform holds it until the reset
    input::setMuted(true);       // a transition mustn't hide it: the game would lose its save
    input::update(pressed);
    CHECK(input::powerButtonJustPressed());
    input::update(pressed);
    CHECK(!input::powerButtonJustPressed());
    input::update({});
    input::setMuted(false);
}

TEST(axis_and_vector_combine_actions_like_godots)
{
    input::resetActions();
    input::update({});
    const uint32_t left = uint32_t(Button::Left), right = uint32_t(Button::Right), up = uint32_t(Button::Up);
    CHECK(input::strength("ui_left") == fx12(0) && input::axis("ui_left", "ui_right") == fx12(0));

    input::update(buttons(right));
    CHECK(input::strength("ui_right") == fx12(1) && input::axis("ui_left", "ui_right") == fx12(1));
    input::update(buttons(left));
    CHECK(input::axis("ui_left", "ui_right") == fx12(-1));
    input::update(buttons(left | right)); // both: they cancel
    CHECK(input::axis("ui_left", "ui_right") == fx12(0));

    input::update(buttons(right));
    const Vector2 straight = input::vector("ui_left", "ui_right", "ui_up", "ui_down");
    CHECK(straight.x == fx12(1) && straight.y == fx12(0));
    input::update(buttons(right | up)); // a diagonal is shortened to length 1
    const Vector2 diagonal = input::vector("ui_left", "ui_right", "ui_up", "ui_down");
    CHECK(diagonal.x > fx12(0) && diagonal.y < fx12(0) && diagonal.x == -diagonal.y);
    CHECK(abs(diagonal.lengthSquared() - fx12(1)) < fx12::fromRaw(64));

    input::setMuted(true); // muted: nothing held
    CHECK(input::axis("ui_left", "ui_right") == fx12(0));
    input::setMuted(false);
    input::update({});
}
