#include "duality/nodes/object/node.h"

#include "duality/core/assert.h"
#include "duality/nodes/object/group_memberships.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/object/signal.h"

#include <cstring>

DL_TYPE(Node, DL_ACCESSOR(processMode, processMode, setProcessMode)); // the name is stored with the node, not a property

static_assert(sizeof(void *) != 4 || sizeof(Node) == 40, "Node has grown: every node in every scene pays for it");

// --- Name and lookup -------------------------------------------------------------

Node *Node::findChild(const char *name, int length) const
{
    if (length < 0)
        length = int(std::strlen(name));
    for (Node &child : children())
    {
        const char *n = child.name();
        if (int(std::strlen(n)) == length && std::memcmp(n, name, size_t(length)) == 0)
            return &child;
    }
    return nullptr;
}

namespace {

// One step of a path: "." stays, ".." goes up, anything else is a child's name.
// Returns the next node (nullptr if missing) and advances `path` past the segment.
Node *step(Node *node, const char *&path, int &length)
{
    const char *end = path;
    while (*end && *end != '/')
        end++;
    length = int(end - path);

    Node *next = node;
    if (length == 2 && path[0] == '.' && path[1] == '.')
        next = node->parent();
    else if (length > 0 && !(length == 1 && path[0] == '.'))
        next = node->findChild(path, length);
    return next;
}

} // namespace

Node *Node::findNode(const char *path) const
{
    // The tree's nodes aren't owned by this one, so a const node can hand out
    // non-const pointers to others (as children() does).
    Node *node = const_cast<Node *>(this);
    while (*path && node)
    {
        int length;
        node = step(node, path, length);
        path += length;
        if (*path == '/')
            path++;
    }
    return node;
}

Node *Node::getNodeChecked(const char *path, const TypeInfo &type) const
{
    Node *node = const_cast<Node *>(this);
    const char *rest = path;
    while (*rest)
    {
        int length;
        Node *next = step(node, rest, length);
        if (!next)
            DL_PANIC("node '%s': getNode(\"%s\"): '%s' has no %s '%.*s'", name(), path,
                     node->name(), length == 2 && rest[0] == '.' ? "parent" : "child", length, rest);
        node = next;
        rest += length;
        if (*rest == '/')
            rest++;
    }
    if (!node->type().inherits(type))
        DL_PANIC("node '%s': getNode<%s>(\"%s\"): '%s' is a %s, not a %s", name(), type.name, path,
                 node->name(), node->type().name, type.name);
    return node;
}

ProcessMode Node::effectiveProcessMode() const
{
    for (const Node *n = this; n; n = n->parent_)
        if (n->processMode_ != ProcessMode::Inherit)
            return n->processMode_;
    return ProcessMode::Pausable;
}

// --- Tree structure ----------------------------------------------------------------

Node::~Node()
{
    if (ownsCoroutines_)
        coroutinesOnExit(); // started outside the tree: its coroutines end with it
    SignalBase::disconnectIncoming(*this); // no signal may call this node any more
    if (tweenRefs_)
        tweensOnDestroy(); // nor any tween step
    if (groupCount_)
        GroupMemberships::removeAll(*this); // nor any group query
    if (weaklyReferenced_)
        emptyWeakRefs();
    // Children are owned elsewhere: unlink them rather than destroy them.
    while (firstChild_)
        removeChild(*firstChild_);
    removeFromParent();
}

void Node::addChild(Node &child)
{
    DL_ASSERT(child.parent_ == nullptr, "addChild: node already has a parent");
    for (Node *ancestor = this; ancestor; ancestor = ancestor->parent_)
        DL_ASSERT(ancestor != &child, "addChild: would make a node its own ancestor");

    // Append at the end of this node's child list.
    child.parent_ = this;
    child.prevSibling_ = lastChild_;
    child.nextSibling_ = nullptr;
    if (lastChild_)
        lastChild_->nextSibling_ = &child;
    else
        firstChild_ = &child;
    lastChild_ = &child;

    if (tree_)
    {
        child.propagateTree(passedToChildren()); // global transforms before onEnterTree / ready
        child.enterTree(*tree_);
    }
    engineChildrenChanged();
}

void Node::removeChild(Node &child)
{
    DL_ASSERT(child.parent_ == this, "removeChild: not a child of this node");

    if (child.tree_)
        child.exitTree();

    // Splice it out of the doubly linked sibling list.
    if (child.prevSibling_)
        child.prevSibling_->nextSibling_ = child.nextSibling_;
    else
        firstChild_ = child.nextSibling_;

    if (child.nextSibling_)
        child.nextSibling_->prevSibling_ = child.prevSibling_;
    else
        lastChild_ = child.prevSibling_;

    child.parent_ = nullptr;
    child.prevSibling_ = nullptr;
    child.nextSibling_ = nullptr;
    engineChildrenChanged();
}

void Node::removeFromParent()
{
    if (parent_)
        parent_->removeChild(*this);
}

void Node::enterTree(SceneTree &tree)
{
    if (tree.singleScreen())
        tree.pinScreens(*this); // before tree_: outside the tree, setting screens uploads nothing
    tree_ = &tree;
    tree.countNodeKind(*this, 1);
    const bool runGame = !tree.editorMode(); // the editor's preview runs no game code
    engineEnterTree();
    if (runGame)
        onEnterTree(); // before the children

    for (Node &child : children())
        child.enterTree(tree);

    // After the children: they are ready before their parent.
    if (!readyDone_ && runGame)
    {
        readyDone_ = true;
        ready();
    }
}

void Node::addToGroup(uint32_t groupId) { GroupMemberships::add(*this, groupId); }
void Node::removeFromGroup(uint32_t groupId) { GroupMemberships::remove(*this, groupId); }
bool Node::isInGroup(uint32_t groupId) const { return GroupMemberships::contains(*this, groupId); }

void Node::queueFree()
{
    DL_ASSERT(tree_, "queueFree: node '%s' isn't in the scene tree", name());
    if (queuedFree_)
        return;
    queuedFree_ = true;
    tree_->queueFree(*this);
}

InheritedState Node::passedToChildren() const { return receivedFromParent(); } // nothing of its own

InheritedState Node::receivedFromParent() const
{
    static const Transform2D identity; // above the root: the world, no transform
    return parent_ ? parent_->passedToChildren() : InheritedState{&identity, true};
}

void Node::propagateTree(InheritedState fromParent)
{
    InheritedState mine = propagate(fromParent);
    for (Node &child : children())
        child.propagateTree(mine);
}

void Node::exitTree()
{
    for (Node &child : children())
        child.exitTree();
    if (!tree_->editorMode())
        onExitTree(); // after the children, while still inside the tree
    engineExitTree();
    if (tweenRefs_)
        tweensOnExit(); // the tweens it owns stop
    if (ownsCoroutines_)
        coroutinesOnExit(); // and its coroutines
    tree_->countNodeKind(*this, -1);
    tree_ = nullptr;
}
