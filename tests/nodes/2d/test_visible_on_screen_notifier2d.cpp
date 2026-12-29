// VisibleOnScreenNotifier2D (nodes/2d/on_screen): its signals as the box and the camera move, on one screen
// and two, while paused, and when a handler removes notifiers in the middle of the pass.

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/canvas_layer.h"
#include "duality/nodes/2d/on_screen/visible_on_screen_notifier2d.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

namespace {

struct Listener : Node2D
{
    int entered = 0, exited = 0;
    Node *removes = nullptr; // taken out of the tree on entering
    void enter()
    {
        entered++;
        if (removes)
            removes->removeFromParent();
    }
    void exit() { exited++; }
    void listenTo(VisibleOnScreenNotifier2D &n)
    {
        n.screenEntered.connect<&Listener::enter>(this);
        n.screenExited.connect<&Listener::exit>(this);
    }
};

void frame(SceneTree &tree, const ScreenLayout &layout = {})
{
    pausing::beginFrame();
    tree.propagate();
    tree.updateCameras(layout);
    tree.updateScreenNotifiers();
}

} // namespace

TEST(screen_notifier_tells_once_when_its_box_enters_and_leaves)
{
    pausing::reset();
    SceneTree tree;
    Listener root;
    VisibleOnScreenNotifier2D box;
    root.addChild(box);
    root.listenTo(box);
    box.size = {20, 10};
    box.position = {-10, 50}; // its right edge touches the screen's left one: still out
    tree.setRoot(root);
    frame(tree);
    CHECK(!box.isOnScreen() && root.entered == 0 && root.exited == 0);
    box.position = {-9, 50};
    frame(tree);
    frame(tree);
    CHECK(box.isOnScreen() && root.entered == 1 && root.exited == 0);
    box.position = {265, 50}; // one pixel left in view
    frame(tree);
    CHECK(box.isOnScreen() && root.exited == 0);
    box.position = {266, 50};
    frame(tree);
    CHECK(!box.isOnScreen() && root.entered == 1 && root.exited == 1);
    tree.unload();
}

TEST(screen_notifier_counts_both_screens_and_not_the_gap)
{
    pausing::reset();
    SceneTree tree;
    Listener root;
    VisibleOnScreenNotifier2D box;
    root.addChild(box);
    root.listenTo(box);
    box.position = {100, 100};
    tree.setRoot(root);
    frame(tree);
    CHECK(root.entered == 1);
    box.position = {100, 224}; // between the screens (192 to 256)
    frame(tree);
    CHECK(!box.isOnScreen() && root.exited == 1);
    box.position = {100, 300}; // on the bottom one
    frame(tree);
    CHECK(box.isOnScreen() && root.entered == 2);
    tree.unload();
}

TEST(screen_notifier_follows_the_camera_except_under_a_canvas_layer)
{
    pausing::reset();
    SceneTree tree;
    Listener root;
    Camera2D camera;
    CanvasLayer hud;
    VisibleOnScreenNotifier2D enemy, badge;
    root.addChild(camera);
    root.addChild(enemy);
    root.addChild(hud);
    hud.addChild(badge);
    root.listenTo(enemy);
    enemy.position = {600, 100};
    badge.position = {20, 20};
    camera.position = {128, 96}; // the middle of the top screen
    tree.setRoot(root);
    frame(tree);
    CHECK(!enemy.isOnScreen() && badge.isOnScreen());
    camera.position = {600, 96};
    frame(tree);
    CHECK(enemy.isOnScreen() && root.entered == 1);
    CHECK(badge.isOnScreen()); // it stays with the screen
    tree.unload();
}

TEST(screen_notifier_waits_while_paused)
{
    pausing::reset();
    SceneTree tree;
    Listener root;
    VisibleOnScreenNotifier2D box;
    root.addChild(box);
    root.listenTo(box);
    box.position = {400, 50};
    tree.setRoot(root);
    frame(tree);
    pausing::setPaused(true);
    box.position = {100, 50};
    frame(tree);
    CHECK(root.entered == 0);
    pausing::setPaused(false);
    frame(tree);
    CHECK(root.entered == 1);
    tree.unload();
    pausing::reset();
}

TEST(screen_notifier_pass_survives_handlers_that_remove_notifiers)
{
    // Whichever of the three is checked first removes another: the one after it, or one further on.
    for (int removed = 0; removed < 3; removed++)
    {
        pausing::reset();
        SceneTree tree;
        Listener root;
        Listener ears[3];
        VisibleOnScreenNotifier2D boxes[3];
        for (int i = 0; i < 3; i++)
        {
            root.addChild(ears[i]);
            root.addChild(boxes[i]);
            ears[i].listenTo(boxes[i]);
            boxes[i].position = {100, 50};
            ears[i].removes = &boxes[removed];
        }
        tree.setRoot(root);
        frame(tree);
        for (int i = 0; i < 3; i++)
            CHECK(boxes[i].isInsideTree() == (i != removed));
        for (int i = 0; i < 3; i++)
            if (i != removed)
                CHECK(boxes[i].isOnScreen() && ears[i].entered == 1);
        CHECK(!boxes[removed].isOnScreen());

        // Back in the tree it starts out of view, and tells again.
        for (Listener &e : ears)
            e.removes = nullptr;
        const int before = ears[removed].entered;
        root.addChild(boxes[removed]);
        frame(tree);
        CHECK(ears[removed].entered == before + 1 && ears[removed].exited == 0);
        tree.unload();
    }
}
