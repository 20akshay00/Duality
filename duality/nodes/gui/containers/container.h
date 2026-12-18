// Container: the base of the controls that place their children (BoxContainer, GridContainer,
// ScrollContainer). Layout runs on demand: when the container enters the tree, when a child is
// added or removed, and after queueSort(), at the next propagation, before the children take
// their transforms. So it costs a flag check per frame, and the editor's preview lays out the same.

#pragma once

#include "duality/nodes/gui/control.h"

/// Places its child controls: the base of HBoxContainer, VBoxContainer, GridContainer and
/// ScrollContainer.
///
/// A `Container` is not placed in scenes itself: pick one of its kinds. Layout costs nothing per
/// frame. It runs when the container enters the tree and when a child is added or removed; after
/// changing a child's size or visibility in code, call `queueSort()`:
///
///     menu->getNode<Button>("Continue")->visible = false;
///     menu->queueSort();
class Container : public Control
{
    DL_NODE(Container, Control)

public:
    /// Lays the children out again at the next transform update: call it after changing a child's size
    /// or visibility in code (adding or removing a child does it already).
    void queueSort() { sortPending_ = true; }
    // Lays the children out now if queued (a ScrollContainer needs its content's layout first).
    void sortIfPending()
    {
        if (sortPending_)
        {
            sortPending_ = false;
            sortChildren();
        }
    }

    InheritedState propagate(InheritedState fromParent) override;

protected:
    Container() = default; // abstract
    virtual void sortChildren() = 0;
    void engineEnterTree() override;
    void engineChildrenChanged() override { queueSort(); }

private:
    bool sortPending_ = true;
};
