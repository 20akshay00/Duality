// Node2D: a node with a position, rotation, scale and visibility.
//
// The local transform (position/rotation/scale) is relative to the nearest
// Node2D ancestor. The scene tree combines them into a global transform once
// per frame, after process():
//     global(child) = global(parent) * local(child)
//
// Visibility is inherited the same way: a node is visible in the tree only if
// it and all its Node2D ancestors are visible. Like Godot, it only affects
// drawing; hidden nodes still run process(). So is modulate (a tint and an alpha):
// what a node is drawn with is its ancestors' modulates times its own, times its
// selfModulate (which its children don't inherit).
//
// Draw order (docs/learning/tilemaps.html, section 2): zIndex, added to the parent's when
// zAsRelative (Godot's z_index / z_as_relative). Higher is in front. A sprite's z
// against the two world layers' (BG2 / BG3) picks its hardware priority: in front
// of both, between them, or behind both. Equal z: later in the tree in front, or,
// under a node with ySortEnabled, lower on screen in front (its y + ySortOrigin,
// the "feet"; the children's subtrees move with them).
//
// Inside process(), globalTransform() and isVisibleInTree() are the values from
// the end of the previous frame (site/internals/frame.md, "Decisions"). A node
// added to the tree gets them at once, before onEnterTree() and ready().

#pragma once

#include "duality/nodes/object/node.h"

/// A node with a position, rotation and scale in the 2D world, relative to its parent.
///
/// The base of everything that has a place on the screens. Its children move, turn and scale with it.
/// Positions are in world pixels: x to the right, y down; the top screen shows y 0 to 192 and the
/// bottom one 256 to 448 unless a `Camera2D` moves the view.
///
/// Use a plain `Node2D` to group things that move together (a ship and its turrets), or as the base of a
/// script that needs a place in the world. Positions and scales are `fx12` fixed-point numbers, as the DS
/// has no floating-point hardware; `rotation` is in binary radians in code (32768 is a full turn).
///
/// `visible` hides a node and its children but they still run `process()` and collide. `modulate` tints
/// and fades a subtree; `zIndex` and `ySortEnabled` set the draw order. Animate them with a tween rather
/// than a counter:
///
///     createTween().tweenProperty(*this, "position", Vector2{128, 96}, 30);  // over 30 frames
///
/// `globalPosition()` is updated once per frame, after every `process()`: inside `process()` it is where
/// the node was at the end of the previous frame.
///
/// A sprite (a small image the hardware draws) that is rotated or scaled takes one of its screen's 32
/// rotation matrices; sprites with the same rotation and scale share one, and past
/// 32 the rest are drawn unrotated (on the screen showing 3D, a `Sprite2D`'s `drawAs` may draw them as quads
/// instead). A tint gives a sprite or a layer (a screen-sized background the hardware draws) its own copy
/// of its palette, its table of colours: 16 copies per kind per screen, and past that it is drawn
/// untinted. See-through sprites take more sprite memory, and all see-through layers on a screen share
/// one opacity. `mosaic` has one block size per screen for sprites and one for layers.
class Node2D : public Node
{
    DL_NODE(Node2D, Node)

public:
    /// Where the node is, in pixels, relative to its parent (in the world for a node without a Node2D
    /// parent).
    Vector2 position;
    /// How far the node is turned, clockwise on screen: degrees in scene files and the editor (in code,
    /// binary radians: 32768 is a full turn). Children turn with it.
    int rotation = 0;  // binary radians: 32768 = full turn, clockwise on screen
    /// How much the node is stretched along its own x and y (1: as is; negative: flipped). Children are
    /// scaled with it. A sprite at a scale other than 1 takes one of a screen's 32 rotation matrices.
    Vector2 scale{1, 1};  // negative = flipped
    /// Whether the node and its children are drawn. Hidden nodes still run process() and still collide.
    bool visible = true;
    /// A tint and an opacity for the node and its children: their colours are multiplied by it (white:
    /// as drawn), and its alpha makes them see-through (255 opaque, 0 invisible).
    ///
    /// A tinted sprite or layer gets its own copy of its palette (16 per kind per screen; past that it's
    /// drawn untinted). See-through sprites take more sprite memory; layers share one opacity per screen
    /// (the frontmost's).
    Color modulate = Color::white();
    /// Like modulate, but for this node only: its children don't inherit it.
    Color selfModulate = Color::white();
    /// Pixelates the node and its children into blocks of this many pixels a side (1: off).
    ///
    /// Each screen has one block size for sprites and one for layers: the largest asked for wins.
    /// Labels share one layer: they pixelate only if every label on the screen asks to.
    /// @range 1 16
    int mosaic = 1;
    /// Draw order: higher is in front. Added to the parent's z when zAsRelative.
    ///
    /// Equal z: later in the tree is in front. A sprite's z against the image layers' (a TileMapLayer's
    /// or Background2D's) puts it in front of, between or behind them.
    /// @group Ordering
    int zIndex = 0;            // -32768..32767 once added up
    /// Whether zIndex is added to the parent's z (true) or used as it is (false).
    /// @group Ordering
    bool zAsRelative = true;   // add the parent's z
    /// Draw the children by their y: lower on the screen is in front (top-down games).
    ///
    /// Each child's y is its position plus its ySortOrigin; a child's own children move with it.
    /// @group Ordering
    bool ySortEnabled = false; // draw the children by their y
    /// For y-sorting under a parent with ySortEnabled: how many pixels below the position count as this
    /// node's y (its feet).
    /// @group Ordering
    int ySortOrigin = 0;       // pixels below the position that count as its y for y-sort

    constexpr Transform2D localTransform() const { return Transform2D::fromTRS(position, rotation, scale); }
    // parent * localTransform(). Not turned and not scaled (most nodes), it is the parent's basis moved to
    // where the position lands: the same numbers (times 1 and 0 are exact in fixed point) with a third of
    // the multiplications, and none under an unturned parent.
    DL_HOT_HELPER constexpr Transform2D transformUnder(const Transform2D &parent) const
    {
        if (rotation != 0 || scale != Vector2{1, 1})
            return parent * localTransform();
        Transform2D t = parent;
        t.origin = parent.isTranslation() ? parent.origin + position : parent * position;
        return t;
    }

    /// The node's position, rotation and scale in the world, combined from its own and its ancestors'.
    ///
    /// Updated once per frame after process(): inside process() it is where the node was at the end of
    /// the previous frame. A node added to the tree has it at once.
    const Transform2D &globalTransform() const { return globalTransform_; }
    /// Where the node is in the world, in pixels (the origin of globalTransform()).
    ///
    /// Updated once per frame after process(): inside process() it is where the node was at the end of
    /// the previous frame.
    Vector2 globalPosition() const { return globalTransform_.origin; }
    /// Whether the node is drawn: it and all its 2D ancestors are visible (as of the end of the previous
    /// frame).
    ///
    /// False also for an item scrolled out of its ScrollContainer's box (see isVisibleBeforeClipping()).
    bool isVisibleInTree() const { return visibleInTree_ && !clippedInTree_; }
    /// Whether it and all its 2D ancestors are visible, even if a ScrollContainer has scrolled it out of
    /// its box. The d-pad can still move the focus to such a control; it is scrolled back into view.
    bool isVisibleBeforeClipping() const { return visibleInTree_; }
    // What the node is drawn with: its ancestors' modulates, its own and its selfModulate
    // (from the end of the previous frame, like the global transform).
    Color drawnModulate() const { return modulateInTree_ * selfModulate; }
    // The mosaic it's drawn with: the largest of its own and its ancestors' (1..16).
    int drawnMosaic() const { return mosaicInTree_; }
    // The nearest Node2D ancestor's global transform (identity without one): with
    // localTransform(), where this node is now, even if it moved during this frame.
    const Transform2D &parentTransform() const;

protected:
    DL_HOT InheritedState propagate(InheritedState fromParent) override; // node2d.cpp (ARM: every Node2D, every frame)
    // Without the ClipBox, which lives only during propagation: a child added between two
    // propagations is clipped at the next one, before anything is drawn.
    InheritedState passedToChildren() const override
    {
        return {&globalTransform_, visibleInTree_, modulateInTree_, mosaicInTree_, clippedInTree_, nullptr,
                receivedFromParent().node3d};
    }
    // A Control (an item of a ScrollContainer) sets it after Node2D::propagate.
    void setClippedInTree(bool clipped) { clippedInTree_ = clipped; }

private:
    Transform2D globalTransform_;
    bool visibleInTree_ = true;
    bool clippedInTree_ = false; // scrolled out of a ScrollContainer's box: not drawn
    Color modulateInTree_ = Color::white(); // the ancestors' modulates times this one's
    uint8_t mosaicInTree_ = 1;              // the largest mosaic of it and its ancestors
};
