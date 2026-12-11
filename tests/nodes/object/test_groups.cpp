// Tests for groups (Node::addToGroup, SceneTree::nodesInGroup / forEachInGroup, group_memberships.h).

#include "duality/nodes/object/group_memberships.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <memory>
#include <string>

namespace {

// The names of the nodes `tree` finds in `group`, in the order it finds them.
std::string namesInGroup(SceneTree &tree, const char *group)
{
    std::string out;
    tree.forEachInGroup(group, [&](Node &node) { out += node.name(); });
    return out;
}

} // namespace

TEST(groups_add_remove_and_ask)
{
    Node a;
    a.setName("a");
    CHECK(!a.isInGroup("burnable"));
    a.addToGroup("burnable");
    a.addToGroup("burnable"); // twice is once
    a.addToGroup("enemy");
    CHECK(a.isInGroup("burnable") && a.isInGroup("enemy") && !a.isInGroup("pickup"));
    CHECK(a.isInGroup(core::hashName("enemy")));
    a.removeFromGroup("burnable");
    a.removeFromGroup("burnable"); // not in it: nothing
    CHECK(!a.isInGroup("burnable") && a.isInGroup("enemy"));
}

TEST(groups_queries_find_nodes_in_the_tree_in_joining_order)
{
    Node root, a, b, c;
    root.setName("r");
    a.setName("a");
    b.setName("b");
    c.setName("c");
    root.addChild(a);
    root.addChild(b);
    root.addChild(c);
    c.addToGroup("burnable");
    a.addToGroup("burnable");
    b.addToGroup("enemy");

    SceneTree tree;
    tree.setRoot(root);
    CHECK(namesInGroup(tree, "burnable") == "ca");
    CHECK(namesInGroup(tree, "enemy") == "b");
    CHECK(namesInGroup(tree, "pickup") == "");

    Node *found[1];
    CHECK(tree.nodesInGroup("burnable", found, 1) == 2); // all of them counted, one written
    CHECK(found[0] == &c);
}

TEST(groups_a_node_outside_the_tree_is_skipped_and_keeps_its_groups)
{
    Node root, a;
    root.setName("r");
    a.setName("a");
    root.addChild(a);
    a.addToGroup("burnable");
    SceneTree tree, other;
    tree.setRoot(root);
    CHECK(namesInGroup(tree, "burnable") == "a");
    CHECK(namesInGroup(other, "burnable") == ""); // the other screen's tree doesn't see it

    root.removeChild(a);
    CHECK(namesInGroup(tree, "burnable") == "");
    CHECK(a.isInGroup("burnable"));

    root.addChild(a); // back in the tree, still in the group
    CHECK(namesInGroup(tree, "burnable") == "a");
}

TEST(groups_a_freed_node_leaves_its_groups)
{
    const int before = GroupMemberships::count();
    Node root;
    root.setName("r");
    SceneTree tree;
    tree.setRoot(root);
    {
        auto a = std::make_unique<Node>();
        a->setName("a");
        a->addToGroup("burnable");
        a->addToGroup("enemy");
        root.addChild(*a);
        CHECK(GroupMemberships::count() == before + 2);
    } // destroyed while in the tree
    CHECK(GroupMemberships::count() == before);
    CHECK(namesInGroup(tree, "burnable") == "");
}

TEST(groups_visit_may_take_nodes_out_of_the_group)
{
    Node root, a, b, c, d;
    root.setName("r");
    a.setName("a");
    b.setName("b");
    c.setName("c");
    d.setName("d");
    for (Node *n : {&a, &b, &c, &d})
    {
        root.addChild(*n);
        n->addToGroup("burnable");
    }
    SceneTree tree;
    tree.setRoot(root);

    // Each visit takes itself and the first node out: every node is still visited once.
    std::string visited;
    tree.forEachInGroup("burnable", [&](Node &node) {
        visited += node.name();
        node.removeFromGroup("burnable");
        a.removeFromGroup("burnable");
    });
    CHECK(visited == "abcd");
    CHECK(namesInGroup(tree, "burnable") == "");
}
