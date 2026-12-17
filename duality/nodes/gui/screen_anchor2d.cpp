#include "duality/nodes/gui/screen_anchor2d.h"

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/canvas_layer.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

DL_TYPE(ScreenAnchor2D,
        DL_FIELD(target),
        DL_FIELD(offset),
        DL_FIELD(keepOnScreen),
        DL_FIELD(screenMargin));

namespace {

bool underCanvasLayer(const Node &node)
{
    for (const Node *n = node.parent(); n; n = n->parent())
        if (n->is<CanvasLayer>())
            return true;
    return false;
}

// The world point at a screen's top-left: its camera's view, or (0, the screen's top in the layout).
// Under a CanvasLayer cameras don't apply.
Vector2 viewOrigin(const SceneTree &tree, Engine engine, const ScreenLayout &layout, bool canvasLayer)
{
    const Camera2D *camera = canvasLayer ? nullptr : tree.cameraFor(engine);
    return camera ? camera->viewOrigin(engine, layout) : Vector2{0, layout.worldTop[int(engine)]};
}

} // namespace

bool ScreenAnchor2D::follow(const SceneTree &tree, const ScreenLayout &layout)
{
    Node *followed = target.get();
    if (!followed)
        return false;

    // The target's place on a screen, in that screen's pixels.
    Engine engine = Engine::Main;
    Vector2 onScreen;
    if (const Node3D *n3 = followed->as<Node3D>())
    {
        const Camera3D *camera = tree.root() ? Camera3D::currentIn(*tree.root()) : nullptr;
        const Vector3 at = n3->globalTransform().origin;
        if (!camera || camera->isPositionBehind(at))
        {
            if (visible)
                hiddenByAnchor_ = true;
            visible = false;
            return true;
        }
        onScreen = camera->unprojectPosition(at); // 3D is drawn by the main engine
    }
    else if (const Node2D *n2 = followed->as<Node2D>())
    {
        // The screen it is on: the one whose view holds it, else the one nearer its y.
        const bool canvasLayer = underCanvasLayer(*n2);
        const Vector2 at = n2->globalPosition();
        const Vector2 mainOrigin = viewOrigin(tree, Engine::Main, layout, canvasLayer);
        const Vector2 subOrigin = viewOrigin(tree, Engine::Sub, layout, canvasLayer);
        auto outside = [&](fx12 y) { return y < 0 ? -y : y >= layout.height ? y - layout.height + 1 : fx12(0); };
        const bool onSub = outside(at.y - subOrigin.y) < outside(at.y - mainOrigin.y);
        engine = onSub ? Engine::Sub : Engine::Main;
        onScreen = at - (onSub ? subOrigin : mainOrigin);
    }
    else
        return false;
    if (hiddenByAnchor_)
    {
        visible = true;
        hiddenByAnchor_ = false;
    }

    onScreen = onScreen + offset;
    if (keepOnScreen)
    {
        onScreen.x = std::clamp(onScreen.x, screenMargin.x, fx12(layout.width) - screenMargin.x);
        onScreen.y = std::clamp(onScreen.y, screenMargin.y, fx12(layout.height) - screenMargin.y);
    }
    const Vector2 world = onScreen + viewOrigin(tree, engine, layout, underCanvasLayer(*this));
    const Node2D *parent2D = parent() ? parent()->as<Node2D>() : nullptr;
    position = parent2D ? parent2D->globalTransform().inverse() * world : world;
    return true;
}

void ScreenAnchor2D::engineEnterTree()
{
    Node2D::engineEnterTree();
    tree()->addAnchor(*this);
}

void ScreenAnchor2D::engineExitTree()
{
    tree()->removeAnchor(*this);
    Node2D::engineExitTree();
}
