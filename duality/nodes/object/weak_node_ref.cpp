#include "duality/nodes/object/weak_node_ref.h"

namespace {
constinit WeakNodeRefBase *first = nullptr; // every reference that isn't empty
} // namespace

void WeakNodeRefBase::pointAt(Node *node)
{
    if (node == node_)
        return;
    if (!node_) // joins the list
    {
        next_ = first;
        if (first)
            first->previous_ = this;
        first = this;
    }
    else if (!node) // leaves it
    {
        (previous_ ? previous_->next_ : first) = next_;
        if (next_)
            next_->previous_ = previous_;
        previous_ = next_ = nullptr;
    }
    node_ = node;
    if (node)
        node->weaklyReferenced_ = true;
}

void WeakNodeRefBase::emptyAllTo(const Node &node)
{
    for (WeakNodeRefBase *ref = first; ref;)
    {
        WeakNodeRefBase *const next = ref->next_;
        if (ref->node_ == &node)
            ref->pointAt(nullptr);
        ref = next;
    }
}

void Node::emptyWeakRefs()
{
    WeakNodeRefBase::emptyAllTo(*this);
    weaklyReferenced_ = false;
}
