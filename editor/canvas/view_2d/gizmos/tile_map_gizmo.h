// TileMapGizmo: a selected TileMapLayer's tile grid over its map (docs/editor-plan.md,
// section 5.6), when the tiles are big enough on screen to see; its bounds are the
// selection outline.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class TileMapGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
};
