// Tests for scene/node: tree structure and the ready() lifecycle.

#include "duality/nodes/object/node.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <string>
#include <vector>

namespace {

// A node that records what happens to it, by name.
struct Probe : Node
{
    std::string name;
    std::vector<std::string> *log;

    Probe(std::string name, std::vector<std::string> &log) : name(std::move(name)), log(&log) {}
    void ready() override { log->push_back("ready " + name); }
    void process() override { log->push_back("process " + name); }
};

std::string childNames(const Node &node)
{
    std::string out;
    for (Node &child : node.children())
        out += static_cast<Probe &>(child).name;
    return out;
}

} // namespace

TEST(children_are_kept_in_insertion_order)
{
    std::vector<std::string> log;
    Probe root("r", log), a("a", log), b("b", log), c("c", log);
    root.addChild(a);
    root.addChild(b);
    root.addChild(c);
    CHECK(childNames(root) == "abc");
    CHECK(a.parent() == &root);
}

TEST(remove_child_relinks_first_middle_and_last)
{
    std::vector<std::string> log;
    Probe root("r", log), a("a", log), b("b", log), c("c", log), d("d", log);
    root.addChild(a); root.addChild(b); root.addChild(c); root.addChild(d);

    root.removeChild(b); // middle
    CHECK(childNames(root) == "acd");
    root.removeChild(a); // first
    CHECK(childNames(root) == "cd");
    root.removeChild(d); // last
    CHECK(childNames(root) == "c");
    root.addChild(a);    // appending after removals still works
    CHECK(childNames(root) == "ca");
    CHECK(b.parent() == nullptr);
}

TEST(invalid_tree_edits_panic)
{
    std::vector<std::string> log;
    Probe root("r", log), a("a", log), b("b", log);
    root.addChild(a);
    a.addChild(b);
    CHECK_PANICS(root.addChild(a)); // already has a parent
    CHECK_PANICS(b.addChild(root)); // would make root its own descendant
    CHECK_PANICS(a.addChild(a));    // its own child
    CHECK_PANICS(root.removeChild(b)); // not a direct child
}

TEST(destroying_a_node_unlinks_it)
{
    std::vector<std::string> log;
    Probe root("r", log), a("a", log);
    root.addChild(a);
    {
        Probe temp("t", log);
        root.addChild(temp);
        Probe grandchild("g", log);
        temp.addChild(grandchild);
        // grandchild is destroyed first (reverse declaration order), then temp.
    }
    CHECK(childNames(root) == "a");
}

TEST(ready_runs_children_first_and_only_once)
{
    std::vector<std::string> log;
    Probe root("r", log), a("a", log), a1("a1", log), b("b", log);
    root.addChild(a);
    a.addChild(a1);
    root.addChild(b);

    SceneTree tree;
    tree.setRoot(root);
    CHECK((log == std::vector<std::string>{"ready a1", "ready a", "ready b", "ready r"}));

    log.clear();
    root.removeChild(b); // leaving and re-entering the tree doesn't repeat ready()
    root.addChild(b);
    CHECK(log.empty());
    CHECK(b.isInsideTree());
}

TEST(adding_to_a_live_tree_readies_the_new_subtree)
{
    std::vector<std::string> log;
    Probe root("r", log), x("x", log), x1("x1", log);
    SceneTree tree;
    tree.setRoot(root);
    log.clear();

    x.addChild(x1); // not in the tree yet: nothing happens
    CHECK(log.empty());
    root.addChild(x);
    CHECK((log == std::vector<std::string>{"ready x1", "ready x"}));
    CHECK(x1.tree() == &tree);
}
