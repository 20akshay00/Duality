// GizmoSet: the canvas's gizmos (gizmo.h), one per engine type that has one, and the
// handle drag in progress (docs/editor-plan.md, section 5.6).
//
// A node's gizmo is its type's, else its nearest base's that has one (by type name):
// StaticBody2D and the game's Coin (an Area2D) both get CollisionObject2D's.
//
//   CollisionObject2D  collision_shape_gizmo.h    RayCast2D    ray_cast_gizmo.h
//   Camera2D           camera_gizmo.h             TileMapLayer tile_map_gizmo.h
//   ShapeCast2D        shape_cast_gizmo.h (the first two's handles together)

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

#include <map>
#include <memory>
#include <string>

class GizmoSet
{
public:
    GizmoSet();

    Gizmo *find(const Node &node) const;

    // Every visible node's gizmo under `root`; the selected one's bright, with handles.
    void drawAll(const GizmoCanvas &canvas, Node *root, const Node *selected, int hoveredHandle) const;
    // The last node in tree order (drawn on top) whose gizmo contains world point `world`.
    Node *pick(Node *root, CanvasPoint world) const;
    bool bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const;

    // A handle drag on `node`.
    void begin(Node &node, int handle);
    bool dragging() const { return node_ != nullptr; }
    Node *node() const { return node_; }
    int handle() const { return handle_; }
    void drag(CanvasPoint world, int grid);
    OrderedJson finish(std::string &label, std::string &problem);
    void cancel();

private:
    std::map<std::string, std::unique_ptr<Gizmo>> byType_;
    Node *node_ = nullptr;
    Gizmo *gizmo_ = nullptr;
    int handle_ = -1;
};
