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
//   onEnterTree()  every time the node enters the tree, parents before children.
//   ready()        once, the first time the node enters the tree; children are
//                  ready before their parent, so a parent can rely on them.
//   process()      every frame, parents before children.
//   onExitTree()   every time the node leaves the tree, children before parents.
//
// C++ caveat: a base class destructor can't call a subclass's override (by
// then the subclass part is already destroyed). So when a node is destroyed
// while still in the tree, ~Node unlinks it but onExitTree() runs only as
// Node's empty version; a subclass that must clean up (like Sprite2D) does so
// in its own destructor.

#pragma once

#include "duality/core/math/transform.h"

class SceneTree; // forward declarations: we only need the names here, not the definitions
class Sprite2D;

// What a node passes down to its children in the per-frame propagation pass:
// the global transform at this point in the tree, and whether things here are
// visible (hiding a node hides its whole subtree, as in Godot).
struct InheritedState
{
    const Transform2D *transform;
    bool visible;
};

class Node
{
public:
    Node() = default;
    virtual ~Node();

    // Copying a node would duplicate its links and corrupt the tree.
    Node(const Node &) = delete;
    Node &operator=(const Node &) = delete;

    // --- Lifecycle: override these --------------------------------------------

    virtual void onEnterTree() {} // every time it enters the tree; parents before children
    virtual void ready() {}       // once, the first time; children before parents
    virtual void process() {}     // every frame; parents before children
    virtual void onExitTree() {}  // every time it leaves the tree; children before parents

    // Type check without RTTI (which the DS build disables): Sprite2D returns
    // itself, everything else nullptr. Lets the renderer find sprites cheaply.
    virtual const Sprite2D *asSprite2D() const { return nullptr; }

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
    // Propagation pass, run by the scene tree after process(), parents first.
    // Receives what the parent passes down and returns what to pass to this
    // node's children. A plain Node has no transform or visibility of its own,
    // so it passes its parent's state through unchanged; Node2D overrides this.
    virtual InheritedState propagate(InheritedState fromParent) { return fromParent; }

private:
    friend class SceneTree; // the tree may call enterTree/exitTree/propagate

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
