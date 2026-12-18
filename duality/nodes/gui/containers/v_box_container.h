// VBoxContainer: a BoxContainer in a column (box_container.h).

#pragma once

#include "duality/nodes/gui/containers/box_container.h"

/// Lays out its child controls in a column, top to bottom.
///
/// Everything else is `BoxContainer`'s: children in tree order, `separation` pixels apart, centred
/// horizontally in the column. With a `size`, `alignment` Begin puts the column at the box's top edge
/// and End at its bottom. Use it for a title or pause menu; the d-pad's up and down then move the
/// focus along it.
class VBoxContainer : public BoxContainer
{
    DL_NODE(VBoxContainer, BoxContainer)

protected:
    bool vertical() const override { return true; }
};
