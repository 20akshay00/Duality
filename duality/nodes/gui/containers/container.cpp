#include "duality/nodes/gui/containers/container.h"

DL_TYPE(Container);

void Container::engineEnterTree()
{
    Control::engineEnterTree();
    queueSort();
}

InheritedState Container::propagate(InheritedState fromParent)
{
    sortIfPending(); // before the children take their transforms from this one
    return Control::propagate(fromParent);
}
