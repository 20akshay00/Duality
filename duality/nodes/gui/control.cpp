#include "duality/nodes/gui/control.h"

#include "duality/nodes/tree/gui_input.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(Control,
        DL_FIELD(size),
        DL_FIELD(focusMode),
        DL_FIELD(autofocus),
        DL_SIGNAL(focusEntered),
        DL_SIGNAL(focusExited),
        DL_SIGNAL(touched),
        DL_SIGNAL(guiInput));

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

void Control::setFocused(bool focused, bool byNavigation)
{
    if (Node *f = findChild("Focus"))
        if (Node2D *f2 = f->as<Node2D>())
            f2->visible = focused;
    engineFocusChanged(focused, byNavigation);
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
    Node2D::engineExitTree();
}
