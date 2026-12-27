// Tests for core/input/player_input.h: input::player(n), alone and in a game several consoles play.

#include "duality/core/input/player_input.h"
#include "tests/check.h"

using input::Button;
using input::PlayerInput;

namespace {

void update(uint32_t buttons, bool touching = false, int x = 0, int y = 0)
{
    input::RawInput raw;
    raw.buttons = buttons;
    raw.touching = touching;
    raw.touchX = x;
    raw.touchY = y;
    input::update(raw);
}

// Leaves the global input as it was found.
struct CleanInput
{
    CleanInput() { reset(); }
    ~CleanInput() { reset(); }
    static void reset()
    {
        input::clearPlayers();
        input::setMuted(false);
        update(0);
        update(0);
    }
};

PlayerInput holding(input::Action a)
{
    PlayerInput in;
    in.actions = 1u << input::actionIndex(a);
    return in;
}

} // namespace

TEST(player_input_alone_player_0_is_this_console)
{
    CleanInput clean;
    update(uint32_t(Button::Right) | uint32_t(Button::A), true, 30, 40);
    const input::Player &me = input::player(0);
    CHECK(me.isPresent());
    CHECK(me.held("ui_right") && me.pressed("ui_right") && !me.released("ui_right"));
    CHECK(me.axis("ui_left", "ui_right") == fx12(1));
    CHECK(me.touch().pressed && me.touch().x == 30 && me.touch().y == 40);
    CHECK(!input::player(1).isPresent());
    CHECK(!input::player(1).held("ui_right") && !input::player(1).touch().held);
    CHECK_PANICS(input::player(input::MAX_PLAYERS));
}

TEST(player_input_together_each_player_has_their_own)
{
    CleanInput clean;
    update(uint32_t(Button::B)); // this console's own: no player's
    PlayerInput inputs[input::MAX_PLAYERS];
    inputs[1] = holding("ui_up");
    inputs[1].touching = true;
    inputs[1].touchX = 10;
    inputs[1].touchY = 20;
    input::setPlayers(inputs, 0b011);
    CHECK(!input::player(0).held("ui_cancel"));
    CHECK(input::player(1).pressed("ui_up") && input::player(1).held("ui_up"));
    CHECK(input::player(1).vector("ui_left", "ui_right", "ui_up", "ui_down") == Vector2(0, -1));
    CHECK(input::player(1).touch().pressed);
    CHECK(input::player(0).isPresent() && !input::player(2).isPresent());

    inputs[1].touchX = 50;
    input::setPlayers(inputs, 0b011);
    CHECK(!input::player(1).pressed("ui_up") && input::player(1).held("ui_up"));
    CHECK(input::player(1).touch().held && input::player(1).touch().dragX() == 40);

    input::setMuted(true); // a transition closing
    CHECK(!input::player(1).held("ui_up") && !input::player(1).touch().held);
    input::setMuted(false);

    input::setPlayers(inputs, 0b001); // player 1 leaves with the button down
    CHECK(!input::player(1).isPresent() && !input::player(1).held("ui_up"));
    CHECK(input::player(1).released("ui_up") && input::player(1).touch().released);

    input::clearPlayers();
    CHECK(input::player(0).held("ui_cancel"));
}

TEST(player_input_sends_what_the_console_holds_even_while_muted)
{
    CleanInput clean;
    update(uint32_t(Button::Start) | uint32_t(Button::Down), true, 255, 191);
    input::setMuted(true);
    PlayerInput sent = input::thisConsolesInput();
    // Muted, the stylus is not read as held; the buttons are.
    CHECK(sent.actions == (holding("ui_accept").actions | holding("ui_down").actions));
    input::setMuted(false);
    sent = input::thisConsolesInput();
    CHECK(sent.touching && sent.touchX == 255 && sent.touchY == 191);
}

TEST(player_input_action_table_hash_follows_the_names)
{
    CleanInput clean;
    const uint32_t before = input::actionTableHash();
    input::bind("ui_accept", {Button::X}); // a player's own buttons change nothing for the others
    CHECK(input::actionTableHash() == before);
    input::bind("test_new_action", {Button::X});
    CHECK(input::actionTableHash() != before);
    input::resetActions();
    CHECK(input::actionTableHash() == before);
}
