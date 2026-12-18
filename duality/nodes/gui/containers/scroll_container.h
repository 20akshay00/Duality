// ScrollContainer: a box that shows part of a longer list and scrolls it (Godot's, reduced).
//
//     { "name": "Inventory", "type": "ScrollContainer", "parent": "Hud",
//       "props": { "position": [128, 96], "size": [200, 120] } },
//     { "name": "Items", "type": "VBoxContainer", "parent": "Inventory", "props": { "separation": 2 } },
//     { "name": "Potion", "type": "Button", "parent": "Inventory/Items", "props": { "size": [190, 18] } }
//
// The first child control is the content (a VBoxContainer or a GridContainer); its child controls
// are the items. Each propagation it lays the content out first, measures the items' extent along
// the axis, places the content at `scroll`, and passes its box down (InheritedState::clip): an item
// that doesn't fit whole is not drawn and takes no touches (Control::propagate), but stays
// reachable by the d-pad. Clipping hides whole items because the DS's windows clip by screen area,
// not by node (docs/game-features-plan.md, F3).
//
// Moving the scroll: the focus (followFocus), a drag or flick on it or on an item (the GUI pass
// hands the drag over, gui_input.h), or code (scrollTo, ensureVisible, scrollToPage). Glides and
// flicks run in engineProcess, so they stop while the tree is paused.

#pragma once

#include "duality/nodes/gui/control.h"

/// A box that shows part of a list too long for it, and scrolls: an inventory, a shop, save slots, a
/// level select.
///
/// Give it a `size` and one child control, the content: a `VBoxContainer` for a list, a `GridContainer`
/// for a grid. The content's own child controls are the items. Only items that fit whole inside the box
/// are drawn; one partly outside is hidden until it scrolls fully in. The d-pad still moves the focus to
/// a hidden item, and the list scrolls to show it (`followFocus`). Dragging the stylus along the list
/// scrolls it, also when the drag starts on an item (the item isn't pressed then), and a flick keeps it
/// moving for a moment. Sliders inside it keep their drags.
///
///     auto *list = getNode<ScrollContainer>("Inventory");
///     list->scrollTo(0);                        // back to the top
///     list->ensureVisible(*getNode<Control>("Inventory/Items/Potion"));
///
/// With `pageSnap`, it rests only on whole pages, each as long as its box: a drag lets go onto the
/// nearest page, a flick turns one page, and the focus turns to the page holding it. Make the box a
/// whole number of rows long, the gap after each row included, so a page holds whole rows.
class ScrollContainer : public Control
{
    DL_NODE(ScrollContainer, Control)

public:
    /// Scroll left and right instead of up and down.
    /// @group Scroll
    bool horizontal = false;
    /// How far the list is scrolled, in pixels from its start (0: the first item at the box's top or
    /// left edge). Kept between 0 and the end of the list.
    /// @group Scroll
    fx12 scroll = 0;
    /// Scroll to show the focused item when the focus moves to one outside the box.
    /// @group Scroll
    bool followFocus = true;
    /// Glide to a new position over a few frames instead of jumping there (following the focus,
    /// scrollTo, page snap).
    /// @group Scroll
    bool smoothScroll = true;
    /// Rest only on whole pages, each the length of the box: a flick turns one page.
    /// @group Scroll
    bool pageSnap = false;

    /// Scrolls to `pixels` from the start of the list (gliding if smoothScroll), kept within the list.
    void scrollTo(fx12 pixels);
    /// Scrolls just enough to show the whole of `item`, a control in the list (with pageSnap: to the
    /// page holding it).
    void ensureVisible(const Control &item);
    /// The page in view, from 0 (the nearest whole page while between two).
    int page() const;
    /// How many pages the list fills, at least 1.
    int pageCount() const { return pageCount_; }
    /// Scrolls to page `index` (from 0), kept within the list.
    void scrollToPage(int index);
    /// The largest scroll: how much of the list doesn't fit in the box, in pixels.
    fx12 maxScroll() const { return maxScroll_; }

    InheritedState propagate(InheritedState fromParent) override;

protected:
    void engineProcess() override;
    void engineGesture(const input::Gestures &gestures) override;
    void engineDescendantFocused(Control &focused, bool byNavigation) override;
    bool engineTakesDrag(const input::Gestures &gestures) const override;

private:
    fx12 along(Vector2 v) const { return horizontal ? v.x : v.y; }
    fx12 boxLength() const { return along(size); }
    Control *content(); // the first child control
    fx12 clamped(fx12 pixels) const;

    ClipBox clip_;
    fx12 maxScroll_ = 0;
    int pageCount_ = 1;
    fx12 glideTarget_ = 0;
    fx12 velocity_ = 0; // a flick's, pixels per frame
    bool gliding_ = false;
    bool dragging_ = false;
};
