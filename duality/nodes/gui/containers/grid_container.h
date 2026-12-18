// GridContainer: lays out its child Controls in rows of `columns`, as Godot's does. Each column is
// as wide as its widest cell and each row as tall as its tallest; a control is centred in its cell.
// Layout is on demand (container.h).
//
//     { "name": "Games", "type": "GridContainer", "parent": "Library",
//       "props": { "columns": 4, "columnSeparation": 8, "rowSeparation": 8 } },
//     { "name": "Tile1", "type": "Button", "parent": "Games", "props": { "size": [48, 48] } }

#pragma once

#include "duality/nodes/gui/containers/container.h"

/// Lays out its child controls in a grid: `columns` to a row, filled left to right, then top to bottom.
///
/// Use it for an inventory, a level select or a library of icons; put it in a `ScrollContainer` when
/// it has more rows than fit on the screen. The d-pad moves the focus between the cells in all four
/// directions.
///
/// It places its visible child controls in tree order. Each column is as wide as its widest control and
/// each row as tall as its tallest, `columnSeparation` and `rowSeparation` pixels apart; a control is
/// centred in its cell. With no `size` of its own the grid is centred on the container; with one, it
/// starts at the box's top-left corner. Children that are not controls stay where they are.
///
/// Layout costs nothing per frame; after changing a child's size or visibility in code, call
/// `queueSort()`.
class GridContainer : public Container
{
    DL_NODE(GridContainer, Container)

public:
    /// How many controls go in a row, 1 or more.
    /// @range 1 32
    /// @group Container
    int columns = 1;
    /// The gap between two columns, in pixels.
    /// @group Container
    int columnSeparation = 4;
    /// The gap between two rows, in pixels.
    /// @group Container
    int rowSeparation = 4;

    // The most columns and rows the layout measures (more columns are counted as this many).
    static constexpr int MAX_COLUMNS = 32;

protected:
    void sortChildren() override;
};
