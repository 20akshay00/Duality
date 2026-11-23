#include "duality/scene/scene_tree.h"

#include "duality/core/assert.h"

void SceneTree::setRoot(Node &root)
{
    DL_ASSERT(root.parent() == nullptr, "SceneTree::setRoot: the root can't have a parent");
    if (root_)
        root_->exitTree();
    root_ = &root;
    root_->enterTree(*this); // recursive: children enter (and become ready) first
}

// --- Process pass ----------------------------------------------------------------

void SceneTree::process()
{
    if (!root_)
        return;

    // A node's process() may add, remove or move nodes. Walking the links while
    // they change could skip nodes or visit one twice. So: first copy a list of
    // every node (parents before children) into frame memory, then call
    // process() on that list.
    frameMemory_.reset();
    nodeCount_ = countNodes(*root_);
    Node **list = frameMemory_.allocArray<Node *>(nodeCount_);
    size_t next = 0;
    listNodes(*root_, list, next);

    for (size_t i = 0; i < nodeCount_; i++)
    {
        // Removed from the tree earlier this frame? Skip it.
        // (Nodes added this frame aren't in the list; they start next frame.)
        if (list[i]->tree_ == this)
            list[i]->process();
    }
}

size_t SceneTree::countNodes(const Node &node)
{
    size_t count = 1;
    for (Node &child : node.children())
        count += countNodes(child);
    return count;
}

// Pre-order: the node itself, then each child's subtree in order.
void SceneTree::listNodes(Node &node, Node **list, size_t &next)
{
    list[next++] = &node;
    for (Node &child : node.children())
        listNodes(child, list, next);
}

// --- Propagation pass ------------------------------------------------------------

void SceneTree::propagate()
{
    if (!root_)
        return;
    static const Transform2D identity; // the root's parent is "the world": no transform
    propagateFrom(*root_, {&identity, true});
}

// Each node turns what its parent passes down into what it passes to its own
// children (Node2D: global = parent * local; visible = parent && own).
void SceneTree::propagateFrom(Node &node, InheritedState fromParent)
{
    InheritedState mine = node.propagate(fromParent);
    for (Node &child : node.children())
        propagateFrom(child, mine);
}
