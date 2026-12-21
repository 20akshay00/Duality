// The inventory view (scenes/inventory_view.scene.json): an ItemBag as a grid of slots filling the
// bottom screen, copied into the game by the editor (Templates > Items > Inventory) and then the
// game's own to restyle. A slot shows its item's icon (data/items.json's "icon", a frame of
// art/items/icons.png) and, past one, how many; the lines under the grid name the focused item and
// describe it. The bag's stacks fill the slots in the order first added.
//
// The bag lives in the game's DL_SAVE struct, not in a scene, so connect the view in code:
//
//     inventory->useItemBag(progress.items);
//     inventory->itemChosen.connect<&Hud::onItemChosen>(this); // void onItemChosen(const char *id)
//     inventory->visible = true; // opens it
//
// It is a focus scope: shown, it takes the d-pad and the stylus, and B (ui_cancel) hides it and gives
// the focus back. A, or a tap on the focused slot, chooses its item; what that does (drink, equip,
// nothing) is the game's. A tap on another slot only focuses it, so the player reads first.
// Labels are drawn in front of every layer, so the scene under the view shows its text through the
// window: hide that scene's Labels while the view is open (put them under one Node2D and hide it).
//
// Its parts are found by name: Grid/Slots/Slot0..N (Buttons, each with a Sprite2D "Icon", a Label
// "Count" and a Sprite2D "Focus"), Name and Description. For more slots, copy the last one: past the
// four rows shown, the grid scrolls by rows. The slots' frames are drawn in art/items/inventory.png,
// a Background2D, so the 128 sprites a screen go to the icons.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/items/any_item_bag.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/tree/scene_tree.h"

/// The inventory: an item bag as a grid of slots, with the focused item's name and description.
/// Open it by showing it; B closes it.
class InventoryView : public Control
{
    DL_NODE(InventoryView, Control)

public:
    /// The player chose a slot holding an item (A, or a tap on the focused slot): the item's id, as in
    /// data/items.json ("potion").
    Signal<const char *> itemChosen;

    static constexpr int MAX_SLOTS = 64;

    /// Shows `bag`, and follows its changes while the view lives. Until called, the slots are empty.
    void useItemBag(const AnyItemBag &bag)
    {
        bag_ = &bag;
        drawn_ = ~0u;
    }

    void ready() override
    {
        Node *slots = getNode<Node>("Grid/Slots");
        for (Node &child : slots->children())
        {
            DL_ASSERT(slotCount_ < MAX_SLOTS, "InventoryView '%s': more than %d slots", name(), MAX_SLOTS);
            Slot &slot = slots_[slotCount_++];
            slot.button = child.as<Button>();
            DL_ASSERT(slot.button, "InventoryView '%s': Grid/Slots/%s is not a Button", name(), child.name());
            slot.icon = slot.button->getNode<Sprite2D>("Icon");
            slot.count = slot.button->getNode<Label>("Count");
            slot.button->pressed.connect<&InventoryView::onPressed>(this);
            slot.button->touched.connect<&InventoryView::onTouched>(this);
        }
        itemName_ = getNode<Label>("Name");
        description_ = getNode<Label>("Description");
        fill();
    }

    void process() override
    {
        if (bag_ && bag_->changes() != drawn_)
            fill();
        const Control *focus = tree()->gui().focus();
        if (focus != described_)
            describe(focus);
        focusLastFrame_ = focus;
    }

private:
    struct Slot
    {
        Button *button = nullptr;
        Sprite2D *icon = nullptr;
        Label *count = nullptr;
    };

    int kinds() const { return bag_ ? bag_->kinds() : 0; }

    int slotOf(const Control *control) const
    {
        for (int i = 0; i < slotCount_; i++)
            if (slots_[i].button == control)
                return i;
        return -1;
    }

    void fill()
    {
        DL_ASSERT(kinds() <= slotCount_, "InventoryView '%s': the bag holds %d kinds of item, the view has %d slots",
                  name(), kinds(), slotCount_);
        for (int i = 0; i < slotCount_; i++)
        {
            Slot &slot = slots_[i];
            slot.icon->visible = i < kinds();
            if (i < kinds())
            {
                slot.icon->frame = bag_->itemAt(i).icon;
                if (bag_->countAt(i) > 1)
                    slot.count->format("%d", bag_->countAt(i));
                else
                    slot.count->setText("");
            }
            else
                slot.count->setText("");
        }
        drawn_ = bag_ ? bag_->changes() : 0;
        described_ = nullptr; // the focused slot may now hold another item, or none
    }

    void describe(const Control *focus)
    {
        const int i = slotOf(focus);
        // A Label shows a strings.csv key's text in the current language (F9), so names may be keys.
        itemName_->setText(i >= 0 && i < kinds() ? bag_->itemAt(i).name : "");
        description_->setText(i >= 0 && i < kinds() ? bag_->itemAt(i).description : "");
        described_ = focus;
    }

    // The stylus came down on a slot (it has the focus now): was it focused already?
    void onTouched() { tapOnFocused_ = tree()->gui().focus() == focusLastFrame_; }

    // A pressed slot has the focus. A press by the stylus chooses only where the tap began on the
    // slot already focused; A always does.
    void onPressed()
    {
        if (!input::pressed("ui_accept") && !tapOnFocused_)
            return;
        const int i = slotOf(tree()->gui().focus());
        if (i >= 0 && i < kinds())
            itemChosen.emit(bag_->itemAt(i).id);
    }

    Slot slots_[MAX_SLOTS];
    int slotCount_ = 0;
    Label *itemName_ = nullptr;
    Label *description_ = nullptr;
    const AnyItemBag *bag_ = nullptr;
    uint32_t drawn_ = ~0u;                   // the bag's changes() when the slots were last filled
    const Control *described_ = nullptr;     // the control whose item the lines show
    const Control *focusLastFrame_ = nullptr; // the focus before this frame's touch
    bool tapOnFocused_ = false;
};
