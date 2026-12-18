#include "duality/nodes/gui/containers/grid_container.h"

DL_TYPE(GridContainer,
        DL_FIELD(columns),
        DL_FIELD(columnSeparation),
        DL_FIELD(rowSeparation));

void GridContainer::sortChildren()
{
    const int cols = columns < 1 ? 1 : columns > MAX_COLUMNS ? MAX_COLUMNS : columns;

    // Pass 1: each column's width; the row heights are summed as rows complete.
    fx12 width[MAX_COLUMNS] = {};
    fx12 height = 0, rowHeight = 0;
    int count = 0;
    for (Node &child : children())
        if (const Control *c = child.as<Control>(); c && c->visible)
        {
            const int col = count % cols;
            if (c->size.x > width[col])
                width[col] = c->size.x;
            if (c->size.y > rowHeight)
                rowHeight = c->size.y;
            if (col == cols - 1)
                height += rowHeight + fx12(rowSeparation), rowHeight = 0;
            count++;
        }
    if (count == 0)
        return;
    if (count % cols != 0)
        height += rowHeight; // the last, partial row
    else
        height -= fx12(rowSeparation);
    const int usedCols = count < cols ? count : cols;
    fx12 total = fx12(columnSeparation) * (usedCols - 1);
    for (int i = 0; i < usedCols; ++i)
        total += width[i];

    // Where the grid's top-left corner is, in the container's space (its box is centred on it).
    const Vector2 corner = size.x > 0 || size.y > 0 ? -size / 2 : Vector2{-total / 2, -height / 2};

    // Pass 2: place each control in its cell. A row's height is known only at its end, so a
    // row is placed once complete.
    Control *row[MAX_COLUMNS];
    int inRow = 0;
    fx12 y = corner.y;
    auto placeRow = [&]() {
        fx12 h = 0;
        for (int i = 0; i < inRow; ++i)
            if (row[i]->size.y > h)
                h = row[i]->size.y;
        fx12 x = corner.x;
        for (int i = 0; i < inRow; ++i)
        {
            row[i]->position = {x + width[i] / 2, y + h / 2};
            x += width[i] + fx12(columnSeparation);
        }
        y += h + fx12(rowSeparation);
        inRow = 0;
    };
    for (Node &child : children())
        if (Control *c = child.as<Control>(); c && c->visible)
        {
            row[inRow++] = c;
            if (inRow == cols)
                placeRow();
        }
    if (inRow)
        placeRow();
}
