// Tests for scene/scene_tree: the process pass (including tree edits during
// it) and the propagation pass (transforms and visibility).

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <functional>
#include <string>
#include <vector>

namespace {

// A node whose process() logs its name and then runs an optional action.
struct Actor : Node
{
    std::string name;
    std::vector<std::string> *log;
    std::function<void()> action;

    Actor(std::string name, std::vector<std::string> &log) : name(std::move(name)), log(&log) {}
    void process() override
    {
        log->push_back(name);
        if (action)
            action();
    }
};

using Log = std::vector<std::string>;

} // namespace

TEST(process_runs_parents_before_children_in_order)
{
    Log log;
    Actor root("r", log), a("a", log), a1("a1", log), a2("a2", log), b("b", log);
    root.addChild(a);
    a.addChild(a1);
    a.addChild(a2);
    root.addChild(b);

    SceneTree tree;
    tree.setRoot(root);
    tree.process();
    CHECK((log == Log{"r", "a", "a1", "a2", "b"}));
    CHECK(tree.nodeCount() == 5);
    CHECK(tree.frameMemory().used() == 5 * sizeof(Node *));
}

TEST(node_removed_during_process_is_skipped_that_frame)
{
    Log log;
    Actor root("r", log), a("a", log), b("b", log);
    root.addChild(a);
    root.addChild(b);
    a.action = [&] { root.removeChild(b); }; // a runs before b and removes it

    SceneTree tree;
    tree.setRoot(root);
    tree.process();
    CHECK((log == Log{"r", "a"}));
}

TEST(node_added_during_process_starts_next_frame)
{
    Log log;
    Actor root("r", log), a("a", log), late("late", log);
    root.addChild(a);
    a.action = [&] {
        if (!late.parent())
            root.addChild(late);
    };

    SceneTree tree;
    tree.setRoot(root);
    tree.process();
    CHECK((log == Log{"r", "a"}));
    log.clear();
    tree.process();
    CHECK((log == Log{"r", "a", "late"}));
}

TEST(node_moved_during_process_runs_once)
{
    Log log;
    Actor root("r", log), a("a", log), b("b", log), arrow("arrow", log);
    root.addChild(a);
    a.addChild(arrow);  // e.g. an arrow held by the bow...
    root.addChild(b);
    a.action = [&] {    // ...detached and handed to the world when fired
        a.removeChild(arrow);
        b.addChild(arrow);
    };

    SceneTree tree;
    tree.setRoot(root);
    tree.process();
    CHECK((log == Log{"r", "a", "arrow", "b"})); // once, at its old position
}

TEST(global_transform_composes_parent_and_local)
{
    Node2D root, parent, child;
    Node plain; // a plain Node in between passes its parent's transform through
    root.addChild(parent);
    parent.addChild(plain);
    plain.addChild(child);

    parent.position = {10, 0};
    parent.rotation = 8192; // 90 degrees clockwise: local +x points to world +y
    child.position = {5, 0};

    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    CHECK(child.globalPosition() == (Vector2{10, 5}));

    parent.scale = {2, 2}; // scale applies to the child's offset too
    tree.propagate();
    CHECK(child.globalPosition() == (Vector2{10, 10}));
}

TEST(visibility_is_inherited_but_process_still_runs)
{
    Log log;
    Node2D root, parent;
    Actor middle("m", log); // plain Node: passes visibility through
    Node2D child;
    root.addChild(parent);
    parent.addChild(middle);
    middle.addChild(child);

    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    CHECK(child.isVisibleInTree());

    parent.visible = false;
    tree.propagate();
    CHECK(!parent.isVisibleInTree() && !child.isVisibleInTree());
    CHECK(child.visible); // its own flag is untouched

    tree.process();
    CHECK((log == Log{"m"})); // hidden nodes still process
}

TEST(root_with_a_parent_panics)
{
    Node parent, child;
    parent.addChild(child);
    SceneTree tree;
    CHECK_PANICS(tree.setRoot(child));
}

namespace {
struct Sleeper : Node
{
    std::string name;
    Log *log;
    Sleeper(std::string n, Log &l) : name(std::move(n)), log(&l) {}
    void onLidClosed() override { log->push_back(name + " paused"); }
    void onLidOpened() override { log->push_back(name + " resumed"); }
    Node *removeOnPower = nullptr; // a handler that changes the tree
    void onPowerButton() override
    {
        log->push_back(name + " power");
        if (removeOnPower)
            removeOnPower->parent()->removeChild(*removeOnPower);
    }
};
} // namespace

TEST(lid_notifies_every_node_parents_first)
{
    Log log;
    Sleeper root("r", log), a("a", log), a1("a1", log), b("b", log);
    root.addChild(a);
    a.addChild(a1);
    root.addChild(b);

    SceneTree tree;
    tree.setRoot(root);
    tree.notifyLid(true);
    CHECK((log == Log{"r paused", "a paused", "a1 paused", "b paused"}));
    log.clear();
    tree.notifyLid(false);
    CHECK((log == Log{"r resumed", "a resumed", "a1 resumed", "b resumed"}));
}

TEST(power_button_notifies_every_node_and_skips_one_a_handler_removed)
{
    Log log;
    Sleeper root("r", log), a("a", log), a1("a1", log), b("b", log);
    root.addChild(a);
    a.addChild(a1);
    root.addChild(b);
    a.removeOnPower = &b; // a's save code frees a later node: it mustn't be called

    SceneTree tree;
    tree.setRoot(root);
    tree.notifyPowerButton();
    CHECK((log == Log{"r power", "a power", "a1 power"}));
}

TEST(tree_on_its_own_takes_the_memory_sizes_asked_for)
{
    // The editor's preview makes its tree with the game's engine limits, not the defaults.
    SceneTree standard;
    CHECK(standard.sceneMemory().capacity() == DL_SCENE_MEMORY && standard.frameMemory().capacity() == DL_FRAME_MEMORY);
    SceneTree big(Engine::Sub, 256 * 1024, 20 * 1024);
    CHECK(big.engine() == Engine::Sub);
    CHECK(big.sceneMemory().capacity() == 256 * 1024 && big.frameMemory().capacity() == 20 * 1024);
}
