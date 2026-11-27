// NodeRef<T>: a member that points at another node of the scene, set from the
// scene file as a path (Godot's exported node references).
//
//     class Turret : public Node2D
//     {
//         DL_NODE(Turret, Node2D)
//     public:
//         NodeRef<Sprite2D> barrel;     // scene file: "props": { "barrel": "Gun/Barrel" }
//         void ready() override { barrel->rotation = 0; }
//     };
//     DL_TYPE(Turret, DL_FIELD(barrel));
//
// The path is relative to the node that owns the member. The loader resolves
// every NodeRef after the whole scene is built and before ready() runs; a
// missing node or one of the wrong type stops loading with a message (it's
// getNode<T> underneath). A NodeRef the scene file doesn't set stays empty.
//
// It is sugar over `barrel = getNode<Sprite2D>("Gun/Barrel")` in ready(): the
// path moves from code into the scene, where the editor can set it.

#pragma once

#include "duality/core/assert.h"
#include "duality/nodes/object/node.h"

template <class T>
class NodeRef : public NodeRefBase
{
public:
    T *get() const { return static_cast<T *>(node_); }
    explicit operator bool() const { return node_ != nullptr; }

    T *operator->() const
    {
        DL_ASSERT(node_, "NodeRef used while empty (path '%s')", path_ ? path_ : "(none)");
        return get();
    }
    T &operator*() const { return *operator->(); }

    // Look the path up from `owner`. Called by the scene loader.
    void resolve(const Node &owner) { node_ = path_ ? owner.getNode<T>(path_) : nullptr; }
};
