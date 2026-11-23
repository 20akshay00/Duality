// SceneTree: holds the root node and runs the per-frame passes over the tree.
//
//   process()    calls process() on every node, parents first
//   propagate()  computes every Node2D's global transform and visibility, parents first
//
// The app loop calls both once per frame (duality/app.cpp).

#pragma once

#include "duality/core/memory/bump_allocator.h"
#include "duality/scene/node.h"

#include <cstddef>

class SceneTree
{
public:
    // Make `root` the root of the tree. It and its whole subtree enter the
    // tree, which calls ready() on nodes that haven't been ready before.
    void setRoot(Node &root);
    Node *root() const { return root_; }

    void process();
    void propagate();

    size_t nodeCount() const { return nodeCount_; } // as of the last process()
    const BumpAllocator &frameMemory() const { return frameMemory_; }

private:
    static size_t countNodes(const Node &node);
    static void listNodes(Node &node, Node **list, size_t &next);
    static void propagateFrom(Node &node, InheritedState fromParent);

    Node *root_ = nullptr;
    size_t nodeCount_ = 0;

    // Scratch memory, reset at the start of every frame.
    StaticBumpAllocator<16 * 1024> frameMemory_{"frame"};
};
