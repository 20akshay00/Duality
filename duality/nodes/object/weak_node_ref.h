// WeakNodeRef<T>: a pointer to a node that may be freed, which is empty once it is (Godot's
// is_instance_valid, or a WeakRef). NodeRef is for the fixed parts of a scene, set in the editor.
//
// The references that point at a node are linked in one list. A node that has any keeps a flag
// (Node::weaklyReferenced_, a spare bit), and as it is freed or destroyed it empties them. So a node
// takes no more memory, reading a reference looks nothing up, and only freeing a flagged node walks
// the list. The other way, a number per node that each read compares, would cost every node 4 bytes
// and couldn't be read safely once the memory held something else.

#pragma once

#include "duality/core/assert.h"
#include "duality/nodes/object/node.h"

/// @page WeakNodeRef
/// Remembers a node that may be freed, such as the enemy a missile follows. It is empty once the node
/// is gone.
///
///     class Missile : public Area2D
///     {
///         DL_NODE(Missile, Area2D)
///
///     public:
///         WeakNodeRef<Enemy> target; // set by whoever fires it: missile->target = enemy;
///
///         void process() override
///         {
///             if (target) // still there
///                 position = position.moveToward(target->position, 2);
///             else
///                 queueFree();
///         }
///     };
///
/// A plain `Enemy *` can't tell: a `ScenePool` uses a freed enemy's memory again, so the pointer would
/// lead to the next enemy spawned there.
///
/// It needs `#include "duality/nodes/object/weak_node_ref.h"`. It empties when `queueFree()` is called on
/// the node, at the end of that frame if it was called on a node above it, and when the node's scene
/// goes. A node that only left the tree through `removeChild()` is still there. For a node that is always in
/// the scene, use a `NodeRef`, which the editor can set.

class WeakNodeRefBase
{
public:
    WeakNodeRefBase(const WeakNodeRefBase &) = delete;
    WeakNodeRefBase &operator=(const WeakNodeRefBase &) = delete;

protected:
    constexpr WeakNodeRefBase() = default;
    ~WeakNodeRefBase() { pointAt(nullptr); }

    void pointAt(Node *node);
    Node *node() const { return node_ && !node_->isQueuedForFree() ? node_ : nullptr; }

private:
    friend class Node; // empties the references to it

    static void emptyAllTo(const Node &node);

    Node *node_ = nullptr;
    WeakNodeRefBase *previous_ = nullptr, *next_ = nullptr; // in the list while node_ is set
};

/// A pointer to a node that empties when the node is freed (see the WeakNodeRef page).
template <class T>
class WeakNodeRef : public WeakNodeRefBase
{
public:
    /// Empty.
    constexpr WeakNodeRef() = default;
    /// A reference to `node`; nullptr for none.
    WeakNodeRef(T *node) { pointAt(node); }
    /// A reference to the same node as `o`.
    WeakNodeRef(const WeakNodeRef &o) { pointAt(o.get()); }
    /// Points at the same node as `o` from now on.
    WeakNodeRef &operator=(const WeakNodeRef &o) { pointAt(o.get()); return *this; }
    /// Points at `node` from now on; nullptr empties it.
    WeakNodeRef &operator=(T *node) { pointAt(node); return *this; }

    /// The node, or nullptr if it is gone or none was set.
    T *get() const { return static_cast<T *>(node()); }
    /// Whether the node is still there.
    explicit operator bool() const { return node() != nullptr; }
    /// The node's members. Stops the game with a message if the reference is empty: check it first.
    T *operator->() const
    {
        T *const there = get();
        DL_ASSERT(there, "WeakNodeRef used while empty: its node was freed, or none was set (check it with if first)");
        return there;
    }
    /// The node itself, which must be there, as for `->`.
    T &operator*() const { return *operator->(); }
};
