#include "duality/nodes/gui/containers/box_container.h"

DL_TYPE(BoxContainer,
        DL_FIELD(separation),
        DL_FIELD(alignment));

void BoxContainer::engineEnterTree()
{
    Control::engineEnterTree();
    queueSort();
}

InheritedState BoxContainer::propagate(InheritedState fromParent)
{
    if (sortPending_)
        sortChildren(); // before the children take their transforms from this one
    return Control::propagate(fromParent);
}

void BoxContainer::sortChildren()
{
    sortPending_ = false;
    const bool v = vertical();
    auto along = [v](Vector2 p) { return v ? p.y : p.x; };

    // The row's length: the children's, and the gaps between them.
    fx12 total = 0;
    int count = 0;
    for (Node &child : children())
        if (const Control *c = child.as<Control>(); c && c->visible)
        {
            total += along(c->size);
            count++;
        }
    if (count == 0)
        return;
    total += fx12(separation) * (count - 1);

    // Where it starts, in the container's space (its box is centred on it, like a Control's).
    const fx12 box = along(size);
    fx12 at = -total / 2;
    if (box > 0 && alignment == BoxAlignment::Begin)
        at = -box / 2;
    else if (box > 0 && alignment == BoxAlignment::End)
        at = box / 2 - total;

    for (Node &child : children())
    {
        Control *c = child.as<Control>();
        if (!c || !c->visible)
            continue;
        const fx12 length = along(c->size);
        const fx12 centre = at + length / 2;
        c->position = v ? Vector2{0, centre} : Vector2{centre, 0};
        at += length + fx12(separation);
    }
}
