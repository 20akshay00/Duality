#include "duality/nodes/2d/on_screen/screen_place.h"

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/canvas_layer.h"
#include "duality/nodes/tree/scene_tree.h"

bool underCanvasLayer(const Node &node)
{
    for (const Node *n = node.parent(); n; n = n->parent())
        if (n->is<CanvasLayer>())
            return true;
    return false;
}

Vector2 screenOrigin(const SceneTree &tree, Engine engine, const ScreenLayout &layout, bool canvasLayer)
{
    const Camera2D *camera = canvasLayer ? nullptr : tree.cameraFor(engine);
    return camera ? camera->viewOrigin(engine, layout) : Vector2{0, layout.worldTop[int(engine)]};
}

ScreenPlace screenPlaceOf(const Node2D &node, const SceneTree &tree, const ScreenLayout &layout)
{
    const bool canvasLayer = underCanvasLayer(node);
    const Vector2 at = node.globalPosition();
    const Vector2 mainOrigin = screenOrigin(tree, Engine::Main, layout, canvasLayer);
    const Vector2 subOrigin = screenOrigin(tree, Engine::Sub, layout, canvasLayer);
    auto outside = [&](fx12 y) { return y < 0 ? -y : y >= layout.height ? y - layout.height + 1 : fx12(0); };
    if (outside(at.y - subOrigin.y) < outside(at.y - mainOrigin.y))
        return {Engine::Sub, at - subOrigin};
    return {Engine::Main, at - mainOrigin};
}
