// ScrollContainer and GridContainer (nodes/gui/containers/) and hand-set focus neighbours: items
// outside the box are not drawn but reachable by the d-pad, the focus scrolls them into view, a drag
// on an item scrolls the list instead of pressing it, a flick coasts, page snap rests on pages.

#include "duality/core/input/input.h"
#include "duality/nodes/gui/containers/grid_container.h"
#include "duality/nodes/gui/containers/scroll_container.h"
#include "duality/nodes/gui/containers/v_box_container.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

using Key = input::Button;

namespace {

struct Presses : Node
{
    int count = 0;
    void press() { count++; }
};

// A list of 10 buttons, 80x20 with no gaps, in a 100x60 box centred at (128, 300): world y 270 to
// 330, on the bottom screen (from y 256). Item i's top is at 270 + 20 i - scroll; 0 to 2 fit.
struct List
{
    static constexpr int N = 10;
    SceneTree tree;
    Node2D root;
    ScrollContainer scroller;
    VBoxContainer items;
    Button buttons[N];
    Node2D looks[N]; // a child of each item: hidden with it
    Presses presses;
    ScreenLayout layout;

    List()
    {
        input::resetActions();
        input::setMuted(false);
        input::update({});
        scroller.position = {128, 300};
        scroller.size = {100, 60};
        scroller.smoothScroll = false;
        items.separation = 0;
        for (int i = 0; i < N; ++i)
        {
            buttons[i].size = {80, 20};
            buttons[i].addChild(looks[i]);
            buttons[i].pressed.connect<&Presses::press>(&presses);
            items.addChild(buttons[i]);
        }
        scroller.addChild(items);
        root.addChild(scroller);
        root.addChild(presses);
        tree.setRoot(root);
        tree.propagate();
    }
    ~List() { tree.unload(); }

    void frame(const input::RawInput &raw = {})
    {
        input::update(raw);
        tree.gui().update(tree.root(), layout);
        tree.process();
        tree.propagate();
    }
    void press(Key b)
    {
        input::RawInput raw;
        raw.buttons = uint32_t(b);
        frame(raw);
        frame();
    }
    static input::RawInput stylus(int x, int worldY)
    {
        input::RawInput raw;
        raw.touching = true;
        raw.touchX = x;
        raw.touchY = worldY - 256;
        return raw;
    }
    bool drawn(int i) const { return buttons[i].isVisibleInTree(); }
    Control *focus() const { return tree.gui().focus(); }
};

} // namespace

TEST(scroll_container_draws_only_the_items_that_fit_whole)
{
    List l;
    CHECK(l.scroller.maxScroll() == 140); // 200 of list in a 60 box
    CHECK(l.buttons[0].globalPosition().y == 280);
    CHECK(l.drawn(0) && l.drawn(1) && l.drawn(2) && !l.drawn(3) && !l.drawn(9));
    CHECK(!l.looks[3].isVisibleInTree());       // an item's children go with it
    CHECK(l.buttons[3].isVisibleBeforeClipping()); // still there for the d-pad

    l.scroller.scroll = 10; // half of item 0 and of item 3 out: neither is drawn
    l.tree.propagate();
    CHECK(!l.drawn(0) && l.drawn(1) && l.drawn(2) && !l.drawn(3));

    l.scroller.scroll = 500; // kept within the list
    l.tree.propagate();
    CHECK(l.scroller.scroll == 140 && l.drawn(9) && l.drawn(7) && !l.drawn(6));
}

TEST(the_dpad_reaches_a_hidden_item_and_scrolls_it_into_view)
{
    List l;
    l.buttons[2].grabFocus();
    l.press(Key::Down);
    CHECK(l.focus() == &l.buttons[3]);
    CHECK(l.scroller.scroll == 20); // just enough: item 3's bottom at the box's bottom
    CHECK(!l.drawn(0) && l.drawn(1) && l.drawn(3));

    l.buttons[0].grabFocus(); // from code too, upwards
    l.frame();
    CHECK(l.scroller.scroll == 0 && l.drawn(0));

    l.scroller.followFocus = false;
    l.buttons[5].grabFocus();
    l.frame();
    CHECK(l.scroller.scroll == 0 && !l.drawn(5));
}

TEST(a_hidden_item_takes_no_touch)
{
    List l;
    // World y 335 is below the box, where item 3 would be (330 to 350).
    CHECK(GuiInput::controlAt(l.root, {128, 335}) != &l.buttons[3]);
    CHECK(GuiInput::controlAt(l.root, {128, 300}) == &l.buttons[1]);
}

TEST(smooth_scroll_glides_to_the_item)
{
    List l;
    l.scroller.smoothScroll = true;
    l.buttons[9].grabFocus();
    l.frame();
    CHECK(l.scroller.scroll > 0 && l.scroller.scroll < 140); // on its way
    for (int i = 0; i < 60; ++i)
        l.frame();
    CHECK(l.scroller.scroll == 140 && l.drawn(9));
}

TEST(a_drag_on_an_item_scrolls_the_list_and_cancels_the_press)
{
    List l;
    l.frame(List::stylus(128, 320)); // on item 2
    l.frame(List::stylus(128, 310));
    l.frame(List::stylus(128, 300)); // 20 up: the list follows
    CHECK(l.scroller.scroll == 20);
    l.frame(List::stylus(128, 300)); // held still before letting go: no flick
    l.frame(List::stylus(128, 300));
    l.frame(List::stylus(128, 300));
    l.frame(List::stylus(128, 300));
    l.frame();
    CHECK(l.presses.count == 0);
    CHECK(l.scroller.scroll == 20);

    l.frame(List::stylus(128, 300)); // a tap still presses
    l.frame();
    CHECK(l.presses.count == 1);
}

TEST(a_flick_coasts_and_stops)
{
    List l;
    l.frame(List::stylus(128, 325));
    for (int y = 315; y >= 275; y -= 10) // 10 px a frame: 600 px/s
        l.frame(List::stylus(128, y));
    const fx12 atRelease = l.scroller.scroll;
    CHECK(atRelease == 50);
    l.frame(); // let go: the first coasting step is in this frame
    CHECK(l.scroller.scroll > atRelease);
    const fx12 afterOne = l.scroller.scroll;
    l.frame();
    CHECK(l.scroller.scroll > afterOne); // still coasting
    for (int i = 0; i < 120; ++i)
        l.frame();
    const fx12 rest = l.scroller.scroll;
    l.frame();
    CHECK(l.scroller.scroll == rest && rest > atRelease && rest <= 140);
}

TEST(page_snap_rests_on_whole_pages)
{
    List l;
    l.scroller.pageSnap = true;
    l.tree.propagate();
    CHECK(l.scroller.pageCount() == 4 && l.scroller.maxScroll() == 180); // 3, 3, 3, 1

    l.buttons[4].grabFocus(); // on page 1
    l.frame();
    CHECK(l.scroller.scroll == 60 && l.scroller.page() == 1);

    // A slow drag down by 20 lets go onto the nearest page, the same one.
    l.frame(List::stylus(128, 290));
    l.frame(List::stylus(128, 300));
    l.frame(List::stylus(128, 310));
    for (int i = 0; i < 4; ++i)
        l.frame(List::stylus(128, 310));
    l.frame();
    CHECK(l.scroller.scroll == 60);

    // A flick upwards turns to the next page.
    l.frame(List::stylus(128, 320));
    for (int y = 310; y >= 280; y -= 10)
        l.frame(List::stylus(128, y));
    l.frame();
    CHECK(l.scroller.scroll == 120 && l.scroller.page() == 2);
}

TEST(a_hand_set_neighbour_comes_before_the_nearest)
{
    List l;
    l.buttons[0].setName("First");
    l.buttons[9].focusNeighbourDown.setPath("../First");
    l.buttons[9].focusNeighbourDown.resolve(l.buttons[9]);
    l.buttons[9].grabFocus();
    l.frame();
    CHECK(l.scroller.scroll == 140);
    l.press(Key::Down); // wraps to the top
    CHECK(l.focus() == &l.buttons[0] && l.scroller.scroll == 0);
    l.press(Key::Down); // no neighbour set: the nearest
    CHECK(l.focus() == &l.buttons[1]);
}

TEST(grid_container_fills_rows_of_columns)
{
    SceneTree tree;
    Node2D root;
    GridContainer grid;
    Button cells[5];
    grid.columns = 3;
    grid.columnSeparation = 2;
    grid.rowSeparation = 4;
    grid.position = {100, 100};
    for (Button &c : cells)
    {
        c.size = {10, 10};
        grid.addChild(c);
    }
    cells[1].size = {20, 16}; // widens column 1 and heightens row 0
    root.addChild(grid);
    tree.setRoot(root);
    tree.propagate();

    // Columns 10, 20, 10 with 2 px gaps: 44 wide; rows 16 and 10 with a 4 px gap: 30 high.
    // Centred on the grid: the corner at (-22, -15).
    CHECK(cells[0].position == (Vector2{-17, -7}));
    CHECK(cells[1].position == (Vector2{0, -7}));
    CHECK(cells[2].position == (Vector2{17, -7}));
    CHECK(cells[3].position == (Vector2{-17, 10}));
    CHECK(cells[4].position == (Vector2{0, 10})); // in column 1: centred in its 20 px

    grid.size = {100, 50}; // with a box: from its top-left corner
    grid.queueSort();
    tree.propagate();
    CHECK(cells[0].position == (Vector2{-45, -17}));
    tree.unload();
}
