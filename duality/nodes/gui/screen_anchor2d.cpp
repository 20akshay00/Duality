#include "duality/nodes/gui/screen_anchor2d.h"

#include "duality/nodes/2d/on_screen/screen_place.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

DL_TYPE(ScreenAnchor2D,
        DL_FIELD(target),
        DL_FIELD(offset),
        DL_FIELD(keepOnScreen),
        DL_FIELD(screenMargin));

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
        const ScreenPlace place = screenPlaceOf(*n2, tree, layout);
        engine = place.engine;
        onScreen = place.pixels;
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
    const Vector2 world = onScreen + screenOrigin(tree, engine, layout, underCanvasLayer(*this));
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
