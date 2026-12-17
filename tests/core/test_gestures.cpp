// Tests for core/input/gesture_recognizer: taps, double taps, long presses, drags and flicks from
// touch sequences, with the default thresholds (dead zone 4 px, tap 15 frames, double tap 18 frames
// and 16 px, long press 30 frames, flick 240 px/s).

#include "duality/core/input/gesture_recognizer.h"
#include "duality/core/input/input.h"
#include "tests/check.h"

namespace {

// Feeds a recognizer the touch states input::update would make.
struct Stylus
{
    input::GestureRecognizer recognizer;
    input::Touch touch;

    Stylus() { recognizer.setSettings({}); }

    const input::Gestures &frame(bool down, int x, int y)
    {
        const bool was = touch.held;
        touch.held = down;
        touch.pressed = down && !was;
        touch.released = !down && was;
        if (down)
        {
            touch.x = x;
            touch.y = y;
            if (touch.pressed)
            {
                touch.startX = x;
                touch.startY = y;
            }
        }
        return recognizer.update(touch);
    }
    const input::Gestures &down(int x, int y) { return frame(true, x, y); }
    const input::Gestures &up() { return frame(false, 0, 0); }
    // Holds still for `frames` frames; true if any of them reported something.
    bool hold(int frames, int x, int y)
    {
        bool any = false;
        for (int i = 0; i < frames; i++)
            any |= down(x, y).any() || recognizer.current().longPress;
        return any;
    }
    void idle(int frames)
    {
        for (int i = 0; i < frames; i++)
            up();
    }
};

} // namespace

TEST(gesture_short_still_touch_is_a_tap_on_release)
{
    Stylus s;
    CHECK(!s.hold(5, 100, 80));
    const input::Gestures &g = s.up();
    CHECK(g.tap && !g.doubleTap && !g.dragEnded);
    CHECK(g.x == 100 && g.y == 80);
}

TEST(gesture_jitter_inside_the_dead_zone_is_not_a_drag)
{
    Stylus s;
    s.down(100, 80);
    s.down(102, 79);
    s.down(97, 82); // 3 px left, 2 px down: inside 4 px
    CHECK(!s.recognizer.current().dragging);
    CHECK(s.up().tap);
}

TEST(gesture_long_touch_is_not_a_tap)
{
    Stylus s;
    s.hold(20, 100, 80);
    CHECK(!s.up().tap);
}

TEST(gesture_second_tap_soon_and_close_is_a_double_tap)
{
    Stylus s;
    s.hold(3, 100, 80);
    CHECK(s.up().tap);
    s.idle(10);
    s.hold(3, 108, 84);
    const input::Gestures &g = s.up();
    CHECK(g.tap && g.doubleTap);
    // A third tap starts a new pair.
    s.idle(2);
    s.hold(3, 108, 84);
    CHECK(s.up().tap && !s.recognizer.current().doubleTap);
}

TEST(gesture_second_tap_too_late_or_too_far_is_a_single_tap)
{
    Stylus s;
    s.hold(3, 100, 80);
    s.up();
    s.idle(30); // past 18 frames
    s.hold(3, 100, 80);
    CHECK(s.up().tap && !s.recognizer.current().doubleTap);

    s.idle(5);
    s.hold(3, 150, 80); // 50 px away
    CHECK(s.up().tap && !s.recognizer.current().doubleTap);
}

TEST(gesture_still_touch_becomes_a_long_press_once)
{
    Stylus s;
    s.down(100, 80);
    int presses = 0, at = 0;
    for (int i = 2; i <= 40; i++)
        if (s.down(100, 80).longPress)
        {
            presses++;
            at = i;
        }
    CHECK(presses == 1 && at == 30);
    CHECK(!s.up().any()); // no tap after a long press
}

TEST(gesture_drag_starts_outside_the_dead_zone_and_deltas_add_up)
{
    Stylus s;
    s.down(100, 80);
    s.down(103, 80);
    const input::Gestures &start = s.down(106, 80);
    CHECK(start.dragStarted && start.dragging);
    CHECK(start.deltaX == 6 && start.deltaY == 0); // counted from where the touch began
    const input::Gestures &next = s.down(110, 85);
    CHECK(!next.dragStarted && next.dragging);
    CHECK(next.deltaX == 4 && next.deltaY == 5);
    CHECK(next.offsetX() == 10 && next.offsetY() == 5);
    // Slow end: a drag, not a flick.
    s.hold(10, 110, 85);
    const input::Gestures &end = s.up();
    CHECK(end.dragEnded && !end.dragging && !end.flick && !end.tap);
}

TEST(gesture_fast_release_is_a_flick_with_its_speed)
{
    Stylus s;
    for (int i = 0; i < 8; i++)
        s.down(20 + 10 * i, 96); // 10 px a frame: 600 px/s
    const input::Gestures &g = s.up();
    CHECK(g.dragEnded && g.flick);
    CHECK(g.flickVelocity.x == fx12(600) && g.flickVelocity.y == 0);
}

TEST(gesture_slow_release_is_not_a_flick)
{
    Stylus s;
    for (int i = 0; i < 20; i++)
        s.down(20 + 3 * i, 96); // 3 px a frame: 180 px/s, under 240
    CHECK(!s.up().flick);
}

TEST(gesture_settings_change_the_thresholds)
{
    Stylus s;
    input::GestureSettings wide;
    wide.deadZone = 20;
    wide.longPressTime = fx12(1); // 60 frames
    s.recognizer.setSettings(wide);
    s.down(100, 80);
    CHECK(!s.down(115, 80).dragging);
    bool longPress = false;
    for (int i = 0; i < 40; i++)
        longPress |= s.down(115, 80).longPress;
    CHECK(!longPress);
}

TEST(gesture_cancel_forgets_the_touch_in_progress)
{
    Stylus s;
    s.down(100, 80);
    s.down(130, 80);
    s.recognizer.cancel();
    s.down(160, 80); // still held: nothing until the stylus comes down again
    CHECK(!s.recognizer.current().dragging);
    CHECK(!s.up().any());
}

TEST(gesture_input_mutes_gestures)
{
    input::update({});
    input::RawInput raw;
    raw.touching = true;
    raw.touchX = 50;
    raw.touchY = 50;
    input::update(raw);
    raw.touchX = 80;
    input::update(raw);
    CHECK(input::gestures().dragging);
    input::setMuted(true);
    CHECK(!input::gestures().dragging);
    input::update({});
    input::setMuted(false);
    CHECK(!input::gestures().dragEnded); // the drag was forgotten, not ended
    input::update({});
}
