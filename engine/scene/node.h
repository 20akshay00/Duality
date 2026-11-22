// Node: the base of everything in the scene tree.
//
// Tree storage is "intrusive": each node holds its own links, so building and
// changing the tree never allocates.
//
//        Bow                 parent_      : up
//      /  |  \               firstChild_  : down to the first child
//     L - S - R              prev/nextSibling_ : along the children of one parent
//                            lastChild_   : makes appending O(1)
//
// A node does NOT own its children's memory; whoever created them does
// (a parent's member variables, later scene memory or a pool). Destroying a
// node just unlinks it and its children from the tree.
//
// Lifecycle (as in Godot):
//   ready()    once, the first time the node enters the tree; children are
//              ready before their parent, so a parent can rely on them.
//   process()  every frame, parents before children.

#pragma once

#include "engine/core/math/transform.h"

class SceneTree; // forward declaration: we only need the name here, not the definition

class Node
{
public:
    Node() = default;
    virtual ~Node();

    // Copying a node would duplicate its links and corrupt the tree.
    Node(const Node &) = delete;
    Node &operator=(const Node &) = delete;

    // --- Lifecycle: override these --------------------------------------------

    virtual void ready() {}
    virtual void process() {}

    // --- Tree structure ---------------------------------------------------------

    void addChild(Node &child);    // appends; the child must not have a parent yet
    void removeChild(Node &child); // unlinks; doesn't destroy anything
    void removeFromParent();       // no-op without a parent

    Node *parent() const { return parent_; }
    bool isInsideTree() const { return tree_ != nullptr; }
    SceneTree *tree() const { return tree_; }

    // Children as a range, for range-based for:
    //     for (Node &child : node.children()) { ... }
    class ChildIterator
    {
        Node *node_;

    public:
        explicit ChildIterator(Node *node) : node_(node) {}
        Node &operator*() const { return *node_; }
        ChildIterator &operator++() { node_ = node_->nextSibling_; return *this; }
        bool operator!=(const ChildIterator &other) const { return node_ != other.node_; }
    };

    struct ChildRange
    {
        Node *first;
        ChildIterator begin() const { return ChildIterator(first); }
        ChildIterator end() const { return ChildIterator(nullptr); }
    };

    ChildRange children() const { return {firstChild_}; }

protected:
    // Transform propagation, run by the scene tree after process(), parents
    // first. Receives the parent's global transform and returns the one to
    // hand to this node's children. A plain Node has no transform of its own,
    // so it passes the parent's through unchanged; Node2D overrides this.
    virtual const Transform2D &propagateTransform(const Transform2D &parentGlobal)
    {
        return parentGlobal;
    }

private:
    friend class SceneTree; // the tree may call enterTree/exitTree/propagateTransform

    void enterTree(SceneTree &tree);
    void exitTree();

    Node *parent_ = nullptr;
    Node *firstChild_ = nullptr;
    Node *lastChild_ = nullptr;
    Node *prevSibling_ = nullptr;
    Node *nextSibling_ = nullptr;

    SceneTree *tree_ = nullptr; // set while the node is inside a scene tree
    bool readyDone_ = false;
};
