// Range, HSlider and VSlider (nodes/gui/range.h, slider.h): values kept between the limits
// on a step, the stylus and the d-pad, the grabber, valueChanged.

#include "duality/core/input/input.h"
#include "duality/nodes/gui/h_slider.h"
#include "duality/nodes/gui/v_slider.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

using Key = input::Button;

namespace {

struct Listener : Node
{
    int changes = 0;
    fx12 last = 0;
    void changed(fx12 v)
    {
        changes++;
        last = v;
    }
};

// A slider centred at (128, 300) (the bottom screen starts at y 256: stylus y 44), its box
// 100 x 16, values 0 to 100 in steps of 10, with a grabber.
template <class S>
struct Panel
{
    SceneTree tree;
    Node2D root;
    S slider;
    Node2D grabber;
    Listener listener;
    ScreenLayout layout;

    Panel()
    {
        input::resetActions();
        input::setMuted(false);
        input::update({});
        slider.position = {128, 300};
        slider.size = {100, 100};
        slider.step = 10;
        slider.setValue(150); // before the tree: kept, then fitted to the limits
        grabber.setName("Grabber");
        slider.addChild(grabber);
        root.addChild(slider);
        root.addChild(listener);
        slider.valueChanged.template connect<&Listener::changed>(&listener);
        tree.setRoot(root);
        tree.propagate();
    }
    ~Panel() { tree.unload(); }

    void frame(const input::RawInput &raw = {})
    {
        input::update(raw);
        tree.gui().update(tree.root(), layout);
        tree.propagate();
    }
    void press(Key b)
    {
        input::RawInput raw;
        raw.buttons = uint32_t(b);
        frame(raw);
        frame();
    }
    static input::RawInput stylus(int x, int y)
    {
        input::RawInput raw;
        raw.touching = true;
        raw.touchX = x;
        raw.touchY = y;
        return raw;
    }
};

} // namespace

TEST(range_fits_its_value_to_the_limits_and_steps)
{
    Panel<HSlider> p;
    CHECK(p.slider.value() == 100 && p.listener.changes == 0); // fitted on entering, not emitted
    CHECK(p.grabber.position.x == 50);                          // the right end
    p.slider.setValue(34);
    CHECK(p.slider.value() == 30 && p.listener.changes == 1 && p.listener.last == 30);
    CHECK(p.grabber.position.x == -20);
    p.slider.setValue(35);
    CHECK(p.slider.value() == 40); // halfway rounds up
    p.slider.setValue(-5);
    CHECK(p.slider.value() == 0 && p.slider.ratio() == 0);
    p.slider.setValue(0);
    CHECK(p.listener.changes == 3); // no change, no signal
    p.slider.step = 0;
    p.slider.setRatio(fx12(1) / 4);
    CHECK(p.slider.value() == 25);
}

TEST(the_stylus_sets_and_drags_a_slider)
{
    Panel<HSlider> p;
    p.frame(p.stylus(98, 44)); // 20 px from the left end of the box (78 .. 178)
    CHECK(p.slider.value() == 20 && p.slider.hasFocus());
    p.frame(p.stylus(160, 80)); // dragged, outside the box: still the slider's
    CHECK(p.slider.value() == 80);
    p.frame(p.stylus(250, 44)); // past the end
    CHECK(p.slider.value() == 100);
    p.frame();                   // lifted
    p.frame(p.stylus(10, 150)); // a touch elsewhere doesn't move it
    CHECK(p.slider.value() == 100);
    p.slider.editable = false;
    p.frame();
    p.frame(p.stylus(98, 44));
    CHECK(p.slider.value() == 100);
}

TEST(the_dpad_moves_a_slider_one_step_along_it)
{
    Panel<HSlider> h;
    h.slider.grabFocus();
    h.press(Key::Left);
    CHECK(h.slider.value() == 90);
    h.press(Key::Right);
    h.press(Key::Right);
    CHECK(h.slider.value() == 100); // at the end
    h.press(Key::Up);               // across: nothing else to focus, the value stays
    CHECK(h.slider.value() == 100);

    Panel<VSlider> v;
    v.slider.setValue(50);
    CHECK(v.grabber.position.y == 0);
    v.slider.grabFocus();
    v.press(Key::Up); // up is more
    CHECK(v.slider.value() == 60 && v.grabber.position.y == -10);
    v.frame(v.stylus(128, 44 + 40)); // 40 px below the centre: 10
    CHECK(v.slider.value() == 10);
}
