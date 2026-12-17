// BoxContainer: lays out its child Controls in a row (HBoxContainer) or a column
// (VBoxContainer), as Godot's do, so a menu's buttons needn't be placed by hand.
//
//     { "name": "Menu", "type": "VBoxContainer", "parent": ".",
//       "props": { "position": [128, 320], "separation": 6 } },
//     { "name": "Play", "type": "Button", "parent": "Menu", "props": { "size": [96, 18] } },
//     { "name": "Options", "type": "Button", "parent": "Menu", "props": { "size": [96, 18] } }
//
// The visible child Controls, in tree order, each by its size, `separation` pixels apart,
// centred across. Along the box: with no size, the row is centred on the container; with
// one, `alignment` puts it at the box's start, centre or end. Other children (a Sprite2D
// background) stay where they are.
//
// Layout costs nothing per frame: it happens when the container enters the tree, when a
// child is added or removed, and after queueSort() (call it after changing a child's size
// or visibility in code), at the next propagation (the game's frame, the editor's preview).

#pragma once

#include "duality/nodes/gui/control.h"

/// Where a container's children go along it when they don't fill it.
enum class BoxAlignment : uint8_t
{
    /// At the start (left, top).
    Begin,
    /// In the middle.
    Center,
    /// At the end (right, bottom).
    End,
};

DL_ENUM(BoxAlignment,
        DL_ENUM_VALUE(BoxAlignment, Begin),
        DL_ENUM_VALUE(BoxAlignment, Center),
        DL_ENUM_VALUE(BoxAlignment, End))

/// Lays out its child controls in a row or a column: the base of HBoxContainer and VBoxContainer.
///
/// A `BoxContainer` is not placed in scenes itself: use `HBoxContainer` for a row or `VBoxContainer`
/// for a column. Use one so a menu's buttons needn't be placed by hand, and so a hidden or added entry
/// moves the others up.
///
/// It places its visible child controls in tree order, each by its `size`, `separation` pixels
/// apart, centred across the row or column. With no `size` of its own, the row is centred on the
/// container; with one, `alignment` puts it at the start, centre or end of the box. Children that are
/// not controls, such as a Sprite2D background, stay where they are. Children don't stretch to fill
/// the box.
///
///     { "name": "Menu", "type": "VBoxContainer", "parent": ".",
///       "props": { "position": [128, 320], "separation": 6 } },
///     { "name": "Play", "type": "Button", "parent": "Menu", "props": { "size": [96, 18] } }
///
/// Layout costs nothing per frame. It runs when the container enters the tree and when a child is
/// added or removed; after changing a child's size or visibility in code, call `queueSort()`:
///
///     menu->getNode<Button>("Continue")->visible = false;
///     menu->queueSort();
class BoxContainer : public Control
{
    DL_NODE(BoxContainer, Control)

public:
    /// The gap between two children, in pixels.
    /// @group Container
    int separation = 4;
    /// Where the children go along its box when they don't fill it (with no size: centred).
    /// @group Container
    BoxAlignment alignment = BoxAlignment::Begin;

    /// Lays the children out again at the next transform update: call it after changing a child's size
    /// or visibility in code (adding or removing a child does it already).
    void queueSort() { sortPending_ = true; }

    InheritedState propagate(InheritedState fromParent) override;

protected:
    BoxContainer() = default; // abstract: HBoxContainer or VBoxContainer
    virtual bool vertical() const = 0;
    void engineEnterTree() override;
    void engineChildrenChanged() override { queueSort(); }

private:
    void sortChildren();
    bool sortPending_ = true;
};
