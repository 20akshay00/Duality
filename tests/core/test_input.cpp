// Tests for core/input: edges and drag tracking derived from raw state.

#include "duality/core/input/input.h"
#include "tests/check.h"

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
