// CanvasItems: what the world view draws, gathered from the preview tree each frame
// (docs/editor-plan.md, section 5.6): every sprite, background image, tile layer,
// label and marker, with its four corners in world pixels and its draw order, plus
// picking (which item is under a point) and the bounds of a node and its children.
//
// Draw order follows the engine's (node2d.h): zIndex, added up when relative, ties
// in tree order; labels are on BG1, in front of everything. Tile layers and background
// images are drawn but not picked by a click (they cover everything behind the
// sprites; select them in the Scene panel).

#pragma once

#include "editor/canvas/view_2d/canvas_view.h"

#include <cstdint>
#include <string>
#include <vector>

class Node;
class Node2D;
class Font;
class Texture;
class TileMapData;

// A Node2D's global transform in floats (the engine's is fx12).
struct CanvasTransform
{
    float a = 1, b = 0, c = 0, d = 1, x = 0, y = 0; // [a b; c d] then + (x, y)
    static CanvasTransform of(const Node2D &node);
    static CanvasTransform parentOf(const Node2D &node);
    CanvasPoint apply(CanvasPoint p) const { return {a * p.x + b * p.y + x, c * p.x + d * p.y + y}; }
    CanvasPoint applyInverse(CanvasPoint p) const; // the identity if it isn't invertible
};

enum class CanvasItemKind
{
    Sprite,     // Sprite2D, AnimatedSprite2D: a frame of a texture
    Background, // Background2D: a background texture
    TileLayer,  // TileMapLayer: a map
    Label,      // Label: a line of its text
    Marker,     // Marker2D: a cross (drawn by the canvas)
};

struct CanvasItem
{
    CanvasItemKind kind;
    Node *node;
    CanvasPoint corners[4]; // world pixels: top-left, top-right, bottom-right, bottom-left of the image
    int z = 0;
    int order = 0;          // tree order
    // What to draw: one of these, by kind.
    const Texture *texture = nullptr;
    int frame = 0;
    const TileMapData *map = nullptr;
    const Font *font = nullptr;
    std::string text;        // one line of a label's
    bool textLayer = false;  // on the text layer: in front of everything
    uint16_t ink = 0, edge = 0;
    int extents = 0; // a marker's cross

    bool pickable() const { return kind != CanvasItemKind::TileLayer && kind != CanvasItemKind::Background; }
};

class CanvasItems
{
public:
    // Gathers from `root` (nothing if null). `textWidth(font, text)`: a label's width in pixels.
    void collect(Node *root, int (*textWidth)(const Font &, const char *));
    const std::vector<CanvasItem> &items() const { return items_; } // back to front

    // The front-most pickable item at a world point; nullptr if none.
    Node *pick(CanvasPoint world) const;
    // Every pickable item's node at a world point, front to back (click-cycling).
    std::vector<Node *> pickAll(CanvasPoint world) const;
    // The world-aligned box around a node's items and its descendants'. False if they have none.
    bool bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const;

private:
    void walk(Node &node, int parentZ, int &order, int (*textWidth)(const Font &, const char *));
    std::vector<CanvasItem> items_;
};

// Is `p` inside the convex quad (corners in order, either winding)?
bool quadContains(const CanvasPoint (&corners)[4], CanvasPoint p);
