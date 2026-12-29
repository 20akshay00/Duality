#include "duality/nodes/2d/on_screen/visible_on_screen_notifier2d.h"

#include "duality/nodes/2d/on_screen/screen_place.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(VisibleOnScreenNotifier2D,
        DL_FIELD(size),
        DL_SIGNAL(screenEntered),
        DL_SIGNAL(screenExited));

void VisibleOnScreenNotifier2D::engineEnterTree()
{
    Node2D::engineEnterTree();
    onScreen_ = false;
    underCanvasLayer_ = underCanvasLayer(*this);
    tree()->addScreenNotifier(*this);
}

void VisibleOnScreenNotifier2D::engineExitTree()
{
    tree()->removeScreenNotifier(*this);
    onScreen_ = false;
    Node2D::engineExitTree();
}
