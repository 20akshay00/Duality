// HBoxContainer: a BoxContainer in a row (box_container.h).

#pragma once

#include "duality/nodes/gui/box_container.h"

/// Lays out its child controls in a row, left to right.
class HBoxContainer : public BoxContainer
{
    DL_NODE(HBoxContainer, BoxContainer)

protected:
    bool vertical() const override { return false; }
};
