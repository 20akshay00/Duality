#include "editor/canvas/view_2d/gizmos/tile_map_gizmo.h"

#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/render/2d/tile_set.h"

void TileMapGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int) const
{
    const TileMapLayer *layer = node.as<TileMapLayer>();
    const TileMapData *map = layer ? layer->map() : nullptr;
    if (!selected || !map)
        return;
    const int size = map->tileSet().tileSize();
    if (float(size) * canvas.zoom() < 6)
        return;
    const CanvasTransform t = CanvasTransform::of(*layer); // tile layers aren't turned or scaled
    const float w = float(map->width() * size), h = float(map->height() * size);
    const ImU32 c = IM_COL32(255, 105, 180, 70);
    for (int x = 1; x < map->width(); x++)
    {
        const CanvasPoint a = canvas.screen({t.x + float(x * size), t.y}), b = canvas.screen({t.x + float(x * size), t.y + h});
        canvas.draw->AddLine({a.x, a.y}, {b.x, b.y}, c);
    }
    for (int y = 1; y < map->height(); y++)
    {
        const CanvasPoint a = canvas.screen({t.x, t.y + float(y * size)}), b = canvas.screen({t.x + w, t.y + float(y * size)});
        canvas.draw->AddLine({a.x, a.y}, {b.x, b.y}, c);
    }
}
