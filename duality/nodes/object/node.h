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
// queueFree() removes the node (and its subtree) from the tree at the end of
// the frame, when no node code is running; a ScenePool instance is then
// destroyed and its slot reused. Until then the node stays valid.
//
// C++ caveat: a base class destructor can't call a subclass's override (by
// then the subclass part is already destroyed). So when a node is destroyed
// while still in the tree, ~Node unlinks it but onExitTree() runs only as
// Node's empty version; a subclass that must clean up (like Sprite2D) does so
// in its own destructor.

#pragma once

#include "duality/core/color.h"
#include "duality/core/math/transform.h"
#include "duality/nodes/object/registry.h"

class SceneTree; // forward declaration: we only need the name here, not the definition
class Tween;
struct Connection;
class SignalBase;

// What a node passes down to its children in the per-frame propagation pass:
// the global transform at this point in the tree, and whether things here are
// visible (hiding a node hides its whole subtree, as in Godot).
struct InheritedState
{
    const Transform2D *transform;
    bool visible;
    Color modulate = Color::white(); // Node2D::modulate, combined down the tree
    uint8_t mosaic = 1;              // Node2D::mosaic: the largest down the tree
};

/// The base of everything in the scene tree: a name, a parent and children.
///
/// A node does nothing by itself; its type decides what it is. Game code derives from a node type and
/// overrides ready() (once, after its children are ready), process() (every frame), onEnterTree() and
/// onExitTree(). A node's name is its path segment: "hud/score" is the child "score" of "hud".
class Node
{
    friend struct DlTypeDef_Node; // Node's registry entry (node.cpp); subclasses use DL_NODE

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
    // The lid (platform/os.h): onPaused() on the frame it closes, before process();
    // the console then sleeps until it opens, and onResumed() runs on the frame after.
    // Every node in the tree, parents first (Godot's application paused / resumed
    // notifications).
    virtual void onPaused() {}
    virtual void onResumed() {}

    // --- Type (see registry.h) ----------------------------------------------------

    static const TypeInfo TYPE;
    virtual const TypeInfo &type() const { return TYPE; } // the most derived registered type

    // Type checks without RTTI (which the DS build disables): walks the chain of
    // registered base types. as<T>() returns nullptr if this isn't a T.
    template <class T> bool is() const { return type().inherits(T::TYPE); }
    template <class T> T *as() { return is<T>() ? static_cast<T *>(this) : nullptr; }
    template <class T> const T *as() const { return is<T>() ? static_cast<const T *>(this) : nullptr; }

    // --- Name and lookup -----------------------------------------------------------

    // The name is not copied: it must outlive the node (a string literal, or the
    // scene data the node was loaded from).
    const char *name() const { return name_ ? name_ : ""; }
    void setName(const char *name) { name_ = name; }

    // Paths are relative to this node: "sun", "sun/moon"; ".." is the parent.
    Node *findChild(const char *name, int length = -1) const; // nullptr if missing
    Node *findNode(const char *path) const;                    // nullptr if missing

    // Like findNode, but a missing node or one of the wrong type is a bug:
    // it stops with a message naming this node, the path and what went wrong.
    template <class T> T *getNode(const char *path) const
    {
        return static_cast<T *>(getNodeChecked(path, T::TYPE));
    }

    // --- Tree structure ---------------------------------------------------------

    void addChild(Node &child);    // appends; the child must not have a parent yet
    void removeChild(Node &child); // unlinks; doesn't destroy anything
    void removeFromParent();       // no-op without a parent

    // Remove this node and its subtree at the end of the frame (SceneTree::applyFrees).
    // Must be inside the tree; calling it again before then does nothing. A pool
    // instance's root is destroyed and its slot freed; a node of the scene itself
    // stays in scene memory (detached) until the scene changes.
    void queueFree();
    bool isQueuedForFree() const { return queuedFree_; }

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

    // --- Tweens (tween.h) -----------------------------------------------------------

    // A tween owned by this node: it stops when this node leaves the tree. Its steps
    // may animate any node.
    Tween &createTween();

protected:
    // Propagation pass, run by the scene tree after process(), parents first.
    // Receives what the parent passes down and returns what to pass to this
    // node's children. A plain Node has no transform or visibility of its own,
    // so it passes its parent's state through unchanged; Node2D overrides this.
    virtual InheritedState propagate(InheritedState fromParent) { return fromParent; }

    // What this node passes to its children, as of the last propagation: lets a
    // node added in the middle of a frame get its global transform at once.
    virtual InheritedState passedToChildren() const;

    // For engine classes (Sprite2D: textures, CollisionObject2D: the overlap pass,
    // AnimatedSprite2D: frames): engineEnterTree runs just before onEnterTree,
    // engineExitTree just after onExitTree, engineProcess just before process.
    // Game classes override onEnterTree/onExitTree/process and need not call the
    // base class, without breaking what the engine class does.
    virtual void engineEnterTree() {}
    virtual void engineExitTree() {}
    virtual void engineProcess() {}
    // A child was added or removed (a container lays them out again).
    virtual void engineChildrenChanged() {}

private:
    friend class SceneTree;  // the tree may call enterTree/exitTree/propagate
    friend class SignalBase; // keeps incoming_ (signal.h)
    friend struct TweenPool; // keeps tweenRefs_ (tween.cpp)

    void enterTree(SceneTree &tree);
    void exitTree();
    void propagateTree(InheritedState fromParent); // propagate() over this subtree, parents first
    InheritedState receivedFromParent() const;     // the parent's passedToChildren(), or the world
    Node *getNodeChecked(const char *path, const TypeInfo &type) const;
    void tweensOnExit();    // tween.cpp: stop the tweens this node owns
    void tweensOnDestroy(); // ... and drop the steps aimed at it

    const char *name_ = nullptr;
    Node *parent_ = nullptr;
    Node *firstChild_ = nullptr;
    Node *lastChild_ = nullptr;
    Node *prevSibling_ = nullptr;
    Node *nextSibling_ = nullptr;

    SceneTree *tree_ = nullptr; // set while the node is inside a scene tree
    bool readyDone_ = false;
    bool queuedFree_ = false;
    uint16_t tweenRefs_ = 0; // tweens this node owns + tween steps aimed at it (0: nothing to tell)
    Connection *incoming_ = nullptr; // signal connections whose handler is on this node
};
