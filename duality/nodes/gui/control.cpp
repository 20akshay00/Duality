#include "duality/nodes/gui/control.h"

#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(Control,
        DL_FIELD(size),
        DL_FIELD(focusMode),
        DL_FIELD(autofocus),
        DL_FIELD(focusNeighbourLeft),
        DL_FIELD(focusNeighbourUp),
        DL_FIELD(focusNeighbourRight),
        DL_FIELD(focusNeighbourDown),
        DL_FIELD(focusScope),
        DL_FIELD(closeOnCancel),
        DL_SIGNAL(focusEntered),
        DL_SIGNAL(focusExited),
        DL_SIGNAL(touched),
        DL_SIGNAL(guiInput),
        DL_SIGNAL(cancelled));

void Control::grabFocus()
{
    if (isInsideTree() && focusMode != FocusMode::None)
        tree()->gui().setFocus(this);
}

void Control::releaseFocus()
{
    if (hasFocus())
        tree()->gui().setFocus(nullptr);
}

bool Control::hasFocus() const { return isInsideTree() && tree()->gui().focus() == this; }

// Half-open, like pixels: x in [left, left + width), left = centre - width / 2.
bool Control::hasPoint(Vector2 world) const
{
    Vector2 p = globalPosition() - size / 2;
    return world.x >= p.x && world.y >= p.y && world.x < p.x + size.x && world.y < p.y + size.y;
}

Control *Control::focusNeighbour(Vector2 direction) const
{
    const NodeRef<Control> &r = direction.x < 0   ? focusNeighbourLeft
                                : direction.x > 0 ? focusNeighbourRight
                                : direction.y < 0 ? focusNeighbourUp
                                                  : focusNeighbourDown;
    return r.get();
}

InheritedState Control::propagate(InheritedState fromParent)
{
    InheritedState mine = Node2D::propagate(fromParent);
    // An item of a ScrollContainer: drawn only if its whole box fits in the container's.
    if (const ClipBox *clip = fromParent.clip; clip && parent() == clip->content && !fromParent.clipped)
    {
        const Vector2 topLeft = globalPosition() - size / 2, bottomRight = topLeft + size;
        mine.clipped = topLeft.x < clip->topLeft.x || topLeft.y < clip->topLeft.y ||
                       bottomRight.x > clip->bottomRight.x || bottomRight.y > clip->bottomRight.y;
        setClippedInTree(mine.clipped);
    }
    // A focus scope shown or hidden (scrolling out of a box doesn't count). Not in the editor,
    // whose tree has no GUI pass, and not in addChild's propagate before the node enters the tree.
    if (focusScope && isVisibleBeforeClipping() != scopeShown_ && isInsideTree() && !tree()->editorMode())
    {
        scopeShown_ = !scopeShown_;
        tree()->gui().scopeShownChanged(*this, scopeShown_);
    }
    return mine;
}

void Control::setFocused(bool focused, bool byNavigation)
{
    if (Node *f = findChild("Focus"))
        if (Node2D *f2 = f->as<Node2D>())
            f2->visible = focused;
    engineFocusChanged(focused, byNavigation);
    if (focused)
        for (Node *p = parent(); p; p = p->parent())
            if (Control *c = p->as<Control>())
                c->engineDescendantFocused(*this, byNavigation);
    (focused ? focusEntered : focusExited).emit();
}

void Control::engineEnterTree()
{
    Node2D::engineEnterTree();
    if (Node *f = findChild("Focus")) // hidden until focused
        if (Node2D *f2 = f->as<Node2D>())
            f2->visible = false;
    if (autofocus)
        tree()->gui().autofocus(*this);
}

void Control::engineExitTree()
{
    tree()->gui().remove(*this);
    scopeShown_ = false; // entering again opens it again
    Node2D::engineExitTree();
}
