#include "editor/canvas/view_2d/gizmos/gizmo_set.h"

#include "duality/nodes/2d/canvas/node2d.h"
#include "editor/canvas/view_2d/gizmos/camera_gizmo.h"
#include "editor/canvas/view_2d/gizmos/physics/collision_shape_gizmo.h"
#include "editor/canvas/view_2d/gizmos/size_box_gizmo.h"
#include "editor/canvas/view_2d/gizmos/label_gizmo.h"
#include "editor/canvas/view_2d/gizmos/physics/navigation_region_gizmo.h"
#include "editor/canvas/view_2d/gizmos/parallax_gizmo.h"
#include "editor/canvas/view_2d/gizmos/particles_gizmo.h"
#include "editor/canvas/view_2d/gizmos/path_gizmo.h"
#include "editor/canvas/view_2d/gizmos/physics/ray_cast_gizmo.h"
#include "editor/canvas/view_2d/gizmos/physics/shape_cast_gizmo.h"
#include "editor/canvas/view_2d/gizmos/screen_anchor_gizmo.h"
#include "editor/canvas/view_2d/gizmos/sound_range_gizmo.h"
#include "editor/canvas/view_2d/gizmos/tile_map_gizmo.h"

#include <functional>

GizmoSet::GizmoSet()
{
    byType_["CollisionObject2D"] = std::make_unique<CollisionShapeGizmo>();
    byType_["RayCast2D"] = std::make_unique<RayCastGizmo>();
    byType_["ShapeCast2D"] = std::make_unique<ShapeCastGizmo>();
    byType_["Camera2D"] = std::make_unique<CameraGizmo>();
    byType_["TileMapLayer"] = std::make_unique<TileMapGizmo>();
    byType_["Label"] = std::make_unique<LabelGizmo>();
    byType_["Control"] = std::make_unique<SizeBoxGizmo>();
    byType_["VisibleOnScreenNotifier2D"] = std::make_unique<SizeBoxGizmo>();
    byType_["Parallax2D"] = std::make_unique<ParallaxGizmo>();
    byType_["NavigationRegion2D"] = std::make_unique<NavigationRegionGizmo>();
    byType_["ScreenAnchor2D"] = std::make_unique<ScreenAnchorGizmo>();
    byType_["Path2D"] = std::make_unique<PathGizmo>();
    byType_["Particles2D"] = std::make_unique<ParticlesGizmo>();
    byType_["AudioStreamPlayer2D"] = std::make_unique<SoundRangeGizmo>();
}

Gizmo *GizmoSet::find(const Node &node) const
{
    for (const TypeInfo *t = &node.type(); t; t = t->base)
    {
        auto it = byType_.find(t->name);
        if (it != byType_.end())
            return it->second.get();
    }
    return nullptr;
}

namespace {

// Visible nodes in tree order (a hidden Node2D hides its branch).
void forEachVisible(Node &node, const std::function<void(Node &)> &f)
{
    if (const Node2D *n2 = node.as<Node2D>(); n2 && !n2->visible)
        return;
    f(node);
    for (Node &child : node.children())
        forEachVisible(child, f);
}

} // namespace

void GizmoSet::drawAll(const GizmoCanvas &canvas, Node *root, const Node *selected, int hoveredHandle) const
{
    if (!root)
        return;
    forEachVisible(*root, [&](Node &n) {
        if (&n == selected)
            return; // drawn last, on top
        if (const Gizmo *g = find(n))
            g->draw(canvas, n, false, -1);
    });
    if (selected)
        if (const Gizmo *g = find(*selected))
            g->draw(canvas, *selected, true, hoveredHandle);
}

Node *GizmoSet::pick(Node *root, CanvasPoint world) const
{
    Node *hit = nullptr;
    if (root)
        forEachVisible(*root, [&](Node &n) {
            if (const Gizmo *g = find(n); g && g->contains(n, world))
                hit = &n;
        });
    return hit;
}

bool GizmoSet::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    const Gizmo *g = find(node);
    return g && g->bounds(node, min, max);
}

void GizmoSet::begin(Node &node, int handle)
{
    gizmo_ = find(node);
    if (!gizmo_)
        return;
    node_ = &node;
    handle_ = handle;
    gizmo_->begin(node, handle);
}

void GizmoSet::drag(CanvasPoint world, int grid)
{
    if (node_)
        gizmo_->drag(*node_, handle_, world, grid);
}

OrderedJson GizmoSet::finish(std::string &label, std::string &problem)
{
    if (!node_)
        return {};
    OrderedJson values = gizmo_->finish(*node_, label, problem);
    node_ = nullptr;
    gizmo_ = nullptr;
    return values;
}

void GizmoSet::cancel()
{
    if (node_)
        gizmo_->cancel(*node_);
    node_ = nullptr;
    gizmo_ = nullptr;
}
