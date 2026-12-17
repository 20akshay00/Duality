// HBoxContainer: a BoxContainer in a row (box_container.h).

#pragma once

#include "duality/nodes/gui/containers/box_container.h"

/// Lays out its child controls in a row, left to right.
///
/// Everything else is `BoxContainer`'s: children in tree order, `separation` pixels apart, centred
/// vertically on the row. With a `size`, `alignment` Begin puts the row at the box's left edge and
/// End at its right. Use it for a row of choices such as Yes and No, or a bar of icon buttons; the
/// d-pad's left and right then move the focus along it.
class HBoxContainer : public BoxContainer
{
    DL_NODE(HBoxContainer, BoxContainer)

protected:
    bool vertical() const override { return false; }
};
