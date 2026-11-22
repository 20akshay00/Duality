#include "engine/scene/scene_tree.h"

#include "engine/core/assert.h"

void SceneTree::setRoot(Node &root)
{
    CF_ASSERT(root.parent() == nullptr, "SceneTree::setRoot: the root can't have a parent");
    if (root_)
        root_->exitTree();
    root_ = &root;
    root_->enterTree(*this);
}

void SceneTree::process()
{
    if (!root_)
        return;

    // Nodes may add, remove or move nodes from inside process(). Following the
    // links while that happens could skip nodes or visit them twice, so first
    // take a snapshot of every node, in order, into frame memory; then process
    // the snapshot. Nodes added this frame start processing next frame; nodes
    // removed this frame are skipped.
    //
    // The snapshot is built one pointer at a time. Consecutive allocations of
    // the same size from a bump allocator are adjacent in memory, so together
    // they form one array.
    frameMemory_.reset();
    Node **list = static_cast<Node **>(frameMemory_.alloc(0, alignof(Node *))); // array start
    nodeCount_ = 0;
    collect(*root_);

    for (size_t i = 0; i < nodeCount_; i++)
        if (list[i]->tree_ == this)
            list[i]->process();
}

void SceneTree::collect(Node &node)
{
    *frameMemory_.make<Node *>(&node) = &node;
    nodeCount_++;
    for (Node &child : node.children())
        collect(child);
}

void SceneTree::updateTransforms()
{
    if (root_)
        propagate(*root_, Transform2D{});
}

void SceneTree::propagate(Node &node, const Transform2D &parentGlobal)
{
    const Transform2D &global = node.propagateTransform(parentGlobal);
    for (Node &child : node.children())
        propagate(child, global);
}
