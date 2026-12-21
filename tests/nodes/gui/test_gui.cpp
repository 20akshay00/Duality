// The GUI (step 8e, docs/learning/transitions.html section 9): focus by autofocus, the
// d-pad and taps; Button presses by ui_accept and by lifting the stylus; what
// hidden, disabled and departing controls do.

#include "duality/core/input/input.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

#include <initializer_list>

using Key = input::Button;

namespace {

struct Listener : Node
{
    int presses = 0, touches = 0, entered = 0, exited = 0;
    void press() { presses++; }
    void touch() { touches++; }
    void enter() { entered++; }
    void exit() { exited++; }

    int taps = 0, dragFrames = 0, dragEnds = 0, lastDeltaX = 0, pressesAtTap = -1;
    void gesture(const input::Gestures &g)
    {
        if (g.tap)
        {
            taps++;
            pressesAtTap = presses;
        }
        dragFrames += g.dragging;
        dragEnds += g.dragEnded;
        lastDeltaX = g.deltaX;
    }
};

// A menu: buttons at world positions (the bottom screen starts at y 256), each
// 64x16, with a "Focus" child.
struct Menu
{
    SceneTree tree;
    Node2D root;
    Button buttons[4];
    Node2D marks[4];
    Listener listener;
    ScreenLayout layout;

    explicit Menu(std::initializer_list<Vector2> places)
    {
        input::resetActions();
        input::setMuted(false);
        input::update({});
        int i = 0;
        for (Vector2 p : places)
        {
            Button &b = buttons[i];
            b.position = p;
            b.size = {64, 16};
            marks[i].setName("Focus");
            b.addChild(marks[i]);
            root.addChild(b);
            b.pressed.connect<&Listener::press>(&listener);
            i++;
        }
        root.addChild(listener);
        tree.setRoot(root);
        tree.propagate();
    }
    ~Menu() { tree.unload(); }

    // One frame: input, the GUI pass, propagate.
    void frame(const input::RawInput &raw = {})
    {
        input::update(raw);
        tree.gui().update(tree.root(), layout);
        tree.propagate();
    }
    void press(Key b)
    {
        frame(keys(uint32_t(b)));
        frame();
    }
    static input::RawInput keys(uint32_t bits)
    {
        input::RawInput raw;
        raw.buttons = bits;
        return raw;
    }
    static input::RawInput stylus(int x, int y) // bottom-screen pixels
    {
        input::RawInput raw;
        raw.touching = true;
        raw.touchX = x;
        raw.touchY = y;
        return raw;
    }
    Control *focus() const { return tree.gui().focus(); }
};

} // namespace

TEST(autofocus_takes_the_focus_and_shows_the_focus_child)
{
    Menu m({{128, 300}, {128, 330}});
    m.buttons[1].autofocus = true;
    m.tree.unload(); // re-enter with autofocus set
    m.tree.setRoot(m.root);
    CHECK(m.focus() == nullptr);
    CHECK(!m.marks[0].visible && !m.marks[1].visible);
    m.frame();
    CHECK(m.focus() == &m.buttons[1] && m.buttons[1].hasFocus());
    CHECK(m.marks[1].visible && !m.marks[0].visible);
}

TEST(dpad_moves_focus_to_the_nearest_control_in_that_direction)
{
    //        0: (100, 300)
    //  1: (40, 340)   2: (100, 360)
    //                 3: (100, 440)
    Menu m({{100, 300}, {40, 340}, {100, 360}, {100, 440}});
    m.buttons[0].grabFocus();
    m.press(Key::Down);
    CHECK(m.focus() == &m.buttons[2]); // straight down (60) beats the diagonal (40 + 2 * 60)
    m.press(Key::Down);
    CHECK(m.focus() == &m.buttons[3]);
    m.press(Key::Down);
    CHECK(m.focus() == &m.buttons[3]); // nothing further: stays
    m.press(Key::Left);
    CHECK(m.focus() == &m.buttons[1]); // the only one to the left: 60 ahead, 100 across
}

TEST(a_near_diagonal_beats_a_far_straight_line)
{
    Menu m({{100, 300}, {110, 320}, {100, 420}});
    m.buttons[0].grabFocus();
    m.press(Key::Down);
    CHECK(m.focus() == &m.buttons[1]); // 20 + 2 * 10 = 40 < 120
}

TEST(accept_presses_the_focused_button_unless_disabled)
{
    Menu m({{100, 300}, {100, 330}});
    m.buttons[0].grabFocus();
    m.press(Key::A);
    CHECK(m.listener.presses == 1);
    m.press(Key::Start); // ui_accept is A and Start
    CHECK(m.listener.presses == 2);
    m.buttons[0].disabled = true;
    m.press(Key::A);
    CHECK(m.listener.presses == 2);
    m.press(Key::B);
    CHECK(m.listener.presses == 2);
}

TEST(a_tap_focuses_the_topmost_control_and_lifting_inside_presses_it)
{
    // 0 and 1 overlap at (100, 300); 1 comes later in the tree, so it is on top.
    Menu m({{100, 300}, {110, 304}, {200, 400}});
    m.buttons[0].touched.connect<&Listener::touch>(&m.listener);
    m.buttons[1].touched.connect<&Listener::touch>(&m.listener);
    m.buttons[1].focusEntered.connect<&Listener::enter>(&m.listener);
    m.frame(Menu::stylus(100, 300 - 256));
    CHECK(m.focus() == &m.buttons[1] && m.listener.touches == 1 && m.listener.entered == 1);
    CHECK(m.listener.presses == 0); // not until the stylus lifts
    m.frame(Menu::stylus(102, 301 - 256));
    m.frame();
    CHECK(m.listener.presses == 1);

    // Sliding out before lifting cancels.
    m.frame(Menu::stylus(100, 300 - 256));
    m.frame(Menu::stylus(10, 10));
    m.frame();
    CHECK(m.listener.presses == 1);

    // A tap on nothing changes nothing.
    m.frame(Menu::stylus(5, 5));
    m.frame();
    CHECK(m.focus() == &m.buttons[1]);
}

TEST(focus_modes_decide_what_takes_the_focus)
{
    Menu m({{100, 300}, {100, 330}, {100, 360}});
    m.buttons[1].focusMode = FocusMode::Touch; // a tap only
    m.buttons[2].focusMode = FocusMode::None;  // never
    m.buttons[0].grabFocus();
    m.press(Key::Down);
    CHECK(m.focus() == &m.buttons[0]); // 1 isn't reachable by the d-pad, 2 not at all
    m.frame(Menu::stylus(100, 330 - 256));
    m.frame();
    CHECK(m.focus() == &m.buttons[1] && m.listener.presses == 1);
    m.frame(Menu::stylus(100, 360 - 256)); // touched, and pressed on release, but no focus
    m.frame();
    CHECK(m.focus() == &m.buttons[1] && m.listener.presses == 2);
    m.buttons[2].grabFocus();
    CHECK(m.focus() == &m.buttons[1]);
}

TEST(hidden_and_departing_controls_lose_the_focus)
{
    Menu m({{100, 300}, {100, 330}});
    m.buttons[0].focusExited.connect<&Listener::exit>(&m.listener);
    m.buttons[0].grabFocus();
    m.buttons[0].visible = false;
    m.tree.propagate();
    m.frame();
    CHECK(m.focus() == nullptr && m.listener.exited == 1);
    m.frame(Menu::stylus(100, 300 - 256)); // hidden: no touch either
    m.frame();
    CHECK(m.focus() == nullptr && m.listener.presses == 0);

    m.buttons[1].grabFocus();
    m.root.removeChild(m.buttons[1]); // leaves the tree: forgotten, no signal
    CHECK(m.focus() == nullptr);
    m.root.addChild(m.buttons[1]);
}

TEST(muted_input_reaches_no_control)
{
    Menu m({{100, 300}});
    m.buttons[0].grabFocus();
    m.frame(Menu::stylus(100, 300 - 256)); // a tap begins...
    input::setMuted(true);                 // ...and a transition starts
    m.frame(Menu::keys(uint32_t(Key::A)));
    m.frame();                              // the stylus lifts, muted
    input::setMuted(false);
    m.frame();
    CHECK(m.listener.presses == 0);
}

TEST(gestures_go_to_the_control_the_touch_began_on)
{
    Menu m({{100, 300}, {200, 300}});
    m.buttons[0].guiInput.connect<&Listener::gesture>(&m.listener);

    // A tap: guiInput first, then the button's press.
    m.frame(Menu::stylus(100, 300 - 256));
    m.frame();
    CHECK(m.listener.taps == 1 && m.listener.pressesAtTap == 0 && m.listener.presses == 1);

    // A drag that leaves the box, across the other button, still goes to the first.
    m.frame(Menu::stylus(100, 300 - 256));
    m.frame(Menu::stylus(120, 300 - 256));
    m.frame(Menu::stylus(200, 300 - 256));
    CHECK(m.listener.dragFrames == 2 && m.listener.lastDeltaX == 80);
    m.frame();
    CHECK(m.listener.dragEnds == 1 && m.listener.taps == 1);
    CHECK(m.listener.presses == 1); // lifted outside its box: no press
}
