#include "duality/scene/node.h"

#include "duality/core/assert.h"

Node::~Node()
{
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
        child.enterTree(*tree_);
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
}

void Node::removeFromParent()
{
    if (parent_)
        parent_->removeChild(*this);
}

void Node::enterTree(SceneTree &tree)
{
    tree_ = &tree;
    onEnterTree(); // before the children

    for (Node &child : children())
        child.enterTree(tree);

    // After the children: they are ready before their parent.
    if (!readyDone_)
    {
        readyDone_ = true;
        ready();
    }
}

void Node::exitTree()
{
    for (Node &child : children())
        child.exitTree();
    onExitTree(); // after the children, while still inside the tree
    tree_ = nullptr;
}
