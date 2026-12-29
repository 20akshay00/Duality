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
#include "duality/core/hash.h"
#include "duality/core/math/linalg/transform.h"
#include "duality/nodes/object/registry.h"
#include "duality/translation/string_table.h"

/// What a pause does to a node (`processMode`).
enum class ProcessMode : uint8_t
{
    /// As its parent; Pausable for a scene's root.
    Inherit,
    /// Stops while the game is paused, during a hit-stop, and on the frames slow motion skips.
    Pausable,
    /// Runs only while the game is paused: a pause menu.
    WhenPaused,
    /// Always runs: the node that opens and closes the pause menu.
    Always,
    /// Never runs.
    Disabled,
};
DL_ENUM(ProcessMode, DL_ENUM_VALUE(ProcessMode, Inherit), DL_ENUM_VALUE(ProcessMode, Pausable),
        DL_ENUM_VALUE(ProcessMode, WhenPaused), DL_ENUM_VALUE(ProcessMode, Always),
        DL_ENUM_VALUE(ProcessMode, Disabled))

class SceneTree; // forward declaration: we only need the name here, not the definition
class Tween;
struct Connection;
class SignalBase;
class Node3D;

// What a node passes down to its children in the per-frame propagation pass:
// the global transform at this point in the tree, and whether things here are
// visible (hiding a node hides its whole subtree, as in Godot).
//
// A ScrollContainer's box (nodes/gui/containers/scroll_container.h): the items, the child controls of
// `content`, are drawn only when their box fits inside it, in world pixels, half-open.
struct ClipBox
{
    Vector2 topLeft, bottomRight;
    const Node *content = nullptr;
};

struct InheritedState
{
    const Transform2D *transform;
    bool visible;
    Color modulate = Color::white(); // Node2D::modulate, combined down the tree
    uint8_t mosaic = 1;              // Node2D::mosaic: the largest down the tree
    bool clipped = false;            // scrolled out of a ScrollContainer's box: visible, not drawn
    const ClipBox *clip = nullptr;   // the nearest ScrollContainer's box above, during propagation only
    const Node3D *node3d = nullptr;  // the nearest Node3D above (nullptr: none); 2D nodes pass it through
};

/// The base of everything in the scene tree: a name, a parent and children.
///
/// A node does nothing by itself; its type decides what it is. A plain `Node` has no position, so it
/// suits what only organises or manages: a group of nodes, a game's rules. Anything with a place on the
/// screens is a `Node2D` or a `Node3D`, which derive from it.
///
/// Game code is a script: a class in one header in `source/` that derives from a node type and has
/// `DL_NODE` in its body. Its public fields become properties set in the scene file or the editor; a
/// `NodeRef` field holds a path to another node. It overrides `ready()` (once, after its children are
/// ready), `process()` (every frame, 60 per second), `onEnterTree()` and `onExitTree()`. A node's name is
/// its path segment: "Hud/Score" is the child "Score" of "Hud", found with `getNode()`.
///
///     class Rules : public Node
///     {
///         DL_NODE(Rules, Node)
///     public:
///         int lives = 3;              // a property
///         NodeRef<Label> livesLabel;  // set in the scene file: "Hud/Lives"
///         void ready() override { livesLabel->format("Lives %d", lives); }
///         void process() override
///         {
///             if (input::pressed("pause"))
///                 tree()->changeScene("menu");
///         }
///     };
///
/// Scene nodes live in the scene memory, 64 KB shared by both screens' trees (raise it in
/// Project Settings > Engine limits); a scene that doesn't fit stops with a message as it loads. `queueFree()`
/// removes a node at the end of the frame. Signal connections and tweens come from fixed pools (by
/// default 256 connections and 32 tweens). When the lid closes, every node gets `onLidClosed()`, and
/// `onLidOpened()` when it opens; on a DSi's power button, `onPowerButton()`.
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

    /// Runs every time the node enters the tree, parents before children.
    ///
    /// Its global position is already up to date. Runs again each time the node is added back.
    virtual void onEnterTree() {}
    /// Runs once, the first time the node enters the tree, after its children's ready().
    ///
    /// The place to find other nodes (getNode) and connect signals: the children are ready by then.
    virtual void ready() {}
    /// Runs every frame (60 per second) while the node is in the tree, parents before children.
    ///
    /// Global positions read here are from the end of the previous frame.
    virtual void process() {}
    /// Runs every time the node leaves the tree, children before parents.
    virtual void onExitTree() {}
    /// Runs when the lid is closed, on that frame before process(); the console then sleeps until it opens.
    ///
    /// Every node in the tree gets it, parents first, paused or not. Save or mute here.
    virtual void onLidClosed() {}
    /// Runs on the frame after the lid opens again, on every node in the tree, parents first.
    virtual void onLidOpened() {}
    /// Runs when the DSi's power button is pressed, on that frame before process(), on every node in
    /// the tree, parents first. Save here: after this frame the console goes back to the menu it
    /// was started from (a short press) or turns off (held), within about 3 seconds.
    ///
    /// Only in a DSi build (`CONSOLE := DSi`, or `DSI_SYSTEM := 1`); a DS has a power switch, which
    /// gives no warning. PC host: F8, and then it quits.
    virtual void onPowerButton() {}
    /// Runs on the frame after the language changes (`translation::setLanguage`), before process(), on
    /// every node in the tree, parents first. Set again any text made with `tr()` here; a Label whose
    /// text is a key follows by itself.
    virtual void onLanguageChanged() {}

    // --- Type (see registry.h) ----------------------------------------------------

    static const TypeInfo TYPE;
    virtual const TypeInfo &type() const { return TYPE; } // the most derived registered type

    // Type checks without RTTI (which the DS build disables): one entry of the type's chain of
    // registered bases (TypeInfo::ancestors), at T's depth, known when compiling.
    /// Whether this node is a T or a type derived from it (`node.is<Sprite2D>()`).
    template <class T> bool is() const { return typeIs<T>(type()); }
    // is<T>() on a type already read: a walk that asks a node several questions reads type(), a virtual
    // call, once.
    template <class T> static bool typeIs(const TypeInfo &t)
    {
        constexpr int depth = registry::detail::typeDepth<T>();
        return t.depth >= depth && t.ancestors[depth] == &T::TYPE;
    }
    /// This node as a T, or nullptr if it isn't one (`if (auto *s = node.as<Sprite2D>()) ...`).
    template <class T> T *as() { return is<T>() ? static_cast<T *>(this) : nullptr; }
    /// This node as a read-only T, or nullptr if it isn't one.
    template <class T> const T *as() const { return is<T>() ? static_cast<const T *>(this) : nullptr; }

    // --- Name and lookup -----------------------------------------------------------

    /// The node's name: its segment in paths ("" if it has none).
    const char *name() const { return name_ ? name_ : ""; }
    /// Renames the node.
    ///
    /// The name is not copied: the string must live as long as the node (a string literal, or a buffer
    /// that outlives it).
    void setName(const char *name) { name_ = name; }

    /// The key's text in the current language (`tr("MENU_START")`), from the game's strings.csv; the
    /// key itself if the table doesn't have it. Valid until the language changes.
    static const char *tr(const char *key) { return translation::tr(key); }

    /// The direct child with this name, or nullptr if there is none.
    ///
    /// `length`: how many characters of `name` to compare (-1: all of it).
    Node *findChild(const char *name, int length = -1) const;
    /// The node at a path relative to this one, or nullptr if there is none.
    ///
    /// Path segments are names separated by '/' ("Sun", "Sun/Moon"); ".." is the parent.
    Node *findNode(const char *path) const;

    /// The node at a path relative to this one, as a T: for nodes that must be there.
    ///
    /// Path segments are names separated by '/' ("Hud/Score"); ".." is the parent. A missing node, or one
    /// that isn't a T, stops the game with a message naming this node, the path and what went wrong. Use
    /// findNode for nodes that may be missing.
    template <class T> T *getNode(const char *path) const
    {
        return static_cast<T *>(getNodeChecked(path, T::TYPE));
    }

    // --- Pausing (nodes/tree/pausing.h) -------------------------------------------

    /// What a pause does to this node and, unless they set their own, to the nodes below it.
    ///
    /// The game pauses with `app::stage().setPaused(true)`. A node that doesn't run keeps its place and
    /// its picture; its process(), animation, Timers, tweens and coroutines wait. A change counts from the
    /// next frame. See the Pausing page.
    ProcessMode processMode() const { return processMode_; }
    /// Sets what a pause does to this node and the nodes below it.
    void setProcessMode(ProcessMode mode) { processMode_ = mode; }
    /// The mode in force: this node's, or with Inherit the nearest one set above it (never Inherit).
    ProcessMode effectiveProcessMode() const;

    // --- Tree structure ---------------------------------------------------------

    /// Adds a child after the existing ones; it must not have a parent yet.
    ///
    /// If this node is in the tree, the child (and its subtree) enters it now. The child's memory is not
    /// taken over: whoever made it keeps it alive.
    void addChild(Node &child);
    /// Detaches a child and its subtree, which leave the tree if this node is in it; nothing is destroyed.
    void removeChild(Node &child);
    /// Detaches this node from its parent, as removeChild does; does nothing without a parent.
    void removeFromParent();

    /// Removes this node and its subtree at the end of the frame; until then it stays valid.
    ///
    /// The node must be in the tree; calling it again before then does nothing. A node made from a
    /// ScenePool is destroyed and its slot reused; a node of the scene itself stays detached until the
    /// scene changes.
    void queueFree();
    /// Whether queueFree() was called and the node is waiting for the end of the frame.
    bool isQueuedForFree() const { return queuedFree_; }

    /// The node's parent, or nullptr if it has none.
    Node *parent() const { return parent_; }
    /// Whether the node is in the running scene tree.
    bool isInsideTree() const { return tree_ != nullptr; }
    /// The scene tree the node is in, or nullptr outside the tree.
    SceneTree *tree() const { return tree_; }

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

    /// The direct children, in tree order, for a range-based for loop.
    ///
    /// `for (Node &child : node.children())` visits each child.
    ChildRange children() const { return {firstChild_}; }

    // --- Groups (group_memberships.h) ---------------------------------------------------

    /// Puts the node in a group, a tag other nodes find it by (`tree()->forEachInGroup("burnable", ...)`).
    ///
    /// Nothing happens if it is in the group already. It stays in the group when it leaves the tree
    /// and comes back, until removeFromGroup() or until it is freed. A scene file's `"groups"` key
    /// does the same. A game has 128 memberships in all (each node in each of its groups); one more
    /// panics.
    void addToGroup(const char *group) { addToGroup(core::hashName(group)); }
    /// Puts the node in the group with this ID (`core::hashName` of its name).
    void addToGroup(uint32_t groupId);
    /// Takes the node out of a group; nothing happens if it isn't in it.
    void removeFromGroup(const char *group) { removeFromGroup(core::hashName(group)); }
    /// Takes the node out of the group with this ID (`core::hashName` of its name).
    void removeFromGroup(uint32_t groupId);
    /// Whether the node is in a group.
    bool isInGroup(const char *group) const { return isInGroup(core::hashName(group)); }
    /// Whether the node is in the group with this ID (`core::hashName` of its name).
    bool isInGroup(uint32_t groupId) const;

    // --- Tweens (tween.h) -----------------------------------------------------------

    /// A new tween owned by this node, to animate properties over time.
    ///
    /// It stops when this node leaves the tree. Its steps may animate any node.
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
    // Just before onLanguageChanged (Label: its key's new text).
    virtual void engineLanguageChanged() {}
    // A child was added or removed (a container lays them out again).
    virtual void engineChildrenChanged() {}

    // The parent's passedToChildren(), or the world above the root.
    InheritedState receivedFromParent() const;

private:
    friend class SceneTree;  // the tree may call enterTree/exitTree/propagate
    friend class SignalBase; // keeps incoming_ (signal.h)
    friend struct TweenPool; // keeps tweenRefs_ (tween.cpp)
    friend struct GroupMemberships; // keeps groupCount_
    friend struct CoroutinePool;    // keeps ownsCoroutines_ (coroutine.cpp)
    friend class WeakNodeRefBase;   // keeps weaklyReferenced_ (weak_node_ref.cpp)

    void enterTree(SceneTree &tree);
    void exitTree();
    DL_HOT void propagateTree(InheritedState fromParent); // propagate() over this subtree, parents first
    Node *getNodeChecked(const char *path, const TypeInfo &type) const;
    void tweensOnExit();    // tween.cpp: stop the tweens this node owns
    void tweensOnDestroy(); // ... and drop the steps aimed at it
    void coroutinesOnExit(); // coroutine.cpp: stop the coroutines this node owns
    void emptyWeakRefs();    // weak_node_ref.cpp: the WeakNodeRefs to this node

    const char *name_ = nullptr;
    Node *parent_ = nullptr;
    Node *firstChild_ = nullptr;
    Node *lastChild_ = nullptr;
    Node *prevSibling_ = nullptr;
    Node *nextSibling_ = nullptr;

    SceneTree *tree_ = nullptr; // set while the node is inside a scene tree
    // Bit-fields: the flags, the process mode and the group count share 2 bytes beside tweenRefs_, so Node
    // stays the size it was before groups.
    bool readyDone_ : 1 = false;
    bool queuedFree_ : 1 = false;
    bool ownsCoroutines_ : 1 = false; // a coroutine of its own started (0: leaving skips the scan)
    bool weaklyReferenced_ : 1 = false; // a WeakNodeRef was set to it (0: freeing it skips the list)
    ProcessMode processMode_ : 3 = ProcessMode::Inherit;
    uint8_t groupCount_ = 0; // its pairs in GroupMemberships (0: ~Node skips the scan)
    uint16_t tweenRefs_ = 0; // tweens this node owns + tween steps aimed at it (0: nothing to tell)
    Connection *incoming_ = nullptr; // signal connections whose handler is on this node
};
