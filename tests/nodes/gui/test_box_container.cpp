// HBoxContainer and VBoxContainer (nodes/gui/containers/box_container.h): children laid out by their
// sizes, the separation and the alignment; again after a child is added, removed or hidden.

#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/containers/h_box_container.h"
#include "duality/nodes/gui/containers/v_box_container.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

TEST(vbox_stacks_its_controls_centred_on_it)
{
    SceneTree tree;
    Node2D root;
    VBoxContainer box;
    Button a, b, c;
    Node2D decoration; // not a Control: left alone
    box.position = {128, 100};
    box.separation = 4;
    a.size = {40, 10};
    b.size = {60, 20};
    c.size = {50, 10};
    decoration.position = {7, 7};
    box.addChild(a);
    box.addChild(decoration);
    box.addChild(b);
    root.addChild(box);
    tree.setRoot(root);
    tree.propagate();

    // 10 + 4 + 20 = 34 long, centred: from -17.
    CHECK(a.position == (Vector2{0, -12}) && b.position == (Vector2{0, 7}));
    CHECK(decoration.position == (Vector2{7, 7}));
    CHECK(a.globalPosition() == (Vector2{128, 88})); // laid out before the children's transforms

    box.addChild(c); // 10 + 4 + 20 + 4 + 10 = 48: from -24
    tree.propagate();
    CHECK(a.position.y == -19 && b.position.y == 0 && c.position.y == 19);

    b.visible = false; // hidden: skipped after queueSort()
    box.queueSort();
    tree.propagate();
    CHECK(a.position.y == -7 && c.position.y == 7); // 10 + 4 + 10: from -12

    box.removeChild(c);
    tree.propagate();
    CHECK(a.position.y == 0);
    tree.unload();
}

TEST(hbox_aligns_its_row_in_its_box)
{
    SceneTree tree;
    Node2D root;
    HBoxContainer box;
    Button a, b;
    box.size = {100, 20};
    box.separation = 0;
    a.size = {20, 10};
    b.size = {30, 10};
    box.addChild(a);
    box.addChild(b);
    root.addChild(box);
    tree.setRoot(root);
    tree.propagate();
    CHECK(a.position == (Vector2{-40, 0}) && b.position == (Vector2{-15, 0})); // Begin: from -50

    box.alignment = BoxAlignment::End;
    box.queueSort();
    tree.propagate();
    CHECK(a.position.x == 10 && b.position.x == 35); // ends at 50

    box.alignment = BoxAlignment::Center;
    box.queueSort();
    tree.propagate();
    CHECK(a.position.x == -15 && b.position.x == 10); // 50 long: from -25
    tree.unload();
}
