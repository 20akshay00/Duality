// VBoxContainer: a BoxContainer in a column (box_container.h).

#pragma once

#include "duality/nodes/gui/box_container.h"

/// Lays out its child controls in a column, top to bottom.
class VBoxContainer : public BoxContainer
{
    DL_NODE(VBoxContainer, BoxContainer)

protected:
    bool vertical() const override { return true; }
};
