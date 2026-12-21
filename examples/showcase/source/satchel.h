// Satchel (scenes/satchel.scene.json, the bottom screen; not in the hub: `run pc satchel`): an
// ItemBag (F10) filled from data/items.json's kinds (a data table, F14: `heal` is its own column). A picks up a potion (at most 9), X the old key (at
// most 1), Y a pebble; B drinks a potion. L saves the bag, R loads it back. One row per kind, in the
// order picked up; the bottom line says what the last press did. Select opens the inventory view
// (source/inventory_view.h, the editor's Templates > Items > Inventory, F10c) on the same bag:
// choosing a potion there drinks it, B closes it.

#pragma once

#include "inventory_view.h"
#include "look.h"
#include "tables.h"

#include "duality/core/input/input.h"
#include "duality/flags/game_flags.h"
#include "duality/items/item_bag.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/save/save.h"

struct SatchelSave
{
    ItemBag<3> items;
    GameFlags<4> flags; // data/flags.json's (F15): the talk scene's story counts in it
};
DL_SAVE(SatchelSave, items, flags)

inline SatchelSave satchelSave; // a global: it outlives the scene

/// The satchel: fills its rows from the bag when it changes; counts items for replays
/// (--print Satchel:held).
class Satchel : public Node2D
{
    DL_NODE(Satchel, Node2D)

public:
    /// The satchel's text, hidden while the inventory is open: Labels are drawn in front of every
    /// layer, so they would show through the view's window.
    NodeRef<Node2D> page;
    /// The rows, one per kind of item held.
    NodeRef<Label> row1;
    NodeRef<Label> row2;
    NodeRef<Label> row3;
    /// The line saying what the last press did.
    NodeRef<Label> report;
    /// The inventory view, hidden until Select opens it.
    NodeRef<InventoryView> inventory;

    /// How many items the bag holds, of every kind.
    int held = 0;

    void ready() override
    {
        setLook(rgb15(6, 4, 2));
        inventory->useItemBag(satchelSave.items);
        inventory->itemChosen.connect<&Satchel::onItemChosen>(this);
    }

    void process() override
    {
        ItemBag<3> &bag = satchelSave.items;
        // While the inventory is open its buttons are the view's; also in the frame B closed it, or B
        // would drink a potion as well.
        const bool inventoryWasOpen = inventoryOpen_;
        inventoryOpen_ = inventory->visible;
        page->visible = !inventoryOpen_;
        if (inventoryOpen_ || inventoryWasOpen)
        {
            if (bag.changes() != drawn_)
                showRows(bag);
            return;
        }
        if (input::pressed("open_bag")) // Select: also "back", so it comes first
        {
            inventory->visible = true;
            inventoryOpen_ = true;
            page->visible = false;
            return;
        }
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("pick_potion"))
            report->format("picked up %d potion", bag.add("potion"));
        if (input::pressed("pick_key"))
            report->format("picked up %d key", bag.add("old_key"));
        if (input::pressed("pick_pebble"))
            report->format("picked up %d pebble", bag.add("pebble"));
        if (input::pressed("drink") && bag.remove("potion"))
            report->format("healed %d", int(tables::items::potion.heal));
        if (input::pressed("save_bag"))
            report->format("save: %s", save::resultName(save::store(satchelSave, "satchel")));
        if (input::pressed("load_bag"))
            report->format("load: %s", save::resultName(save::load(satchelSave, "satchel")));

        if (bag.changes() != drawn_)
            showRows(bag);
    }

private:
    void onItemChosen(const char *id)
    {
        const ItemDef &item = *items::find(id);
        if (item.hasTag("consumable") && satchelSave.items.remove(id))
            report->format("healed %d", int(tables::items::find(id)->heal));
        else
            report->format("%s: nothing happens", item.name);
    }

    void showRows(const ItemBag<3> &bag)
    {
        Label *rows[] = {row1.get(), row2.get(), row3.get()};
        held = 0;
        for (int i = 0; i < 3; i++)
        {
            if (i < bag.kinds())
            {
                const ItemDef &item = bag.itemAt(i);
                rows[i]->format("%-10s x%d  %s", item.name, bag.countAt(i), item.description);
                held += bag.countAt(i);
            }
            else
                rows[i]->setText(i == 0 && bag.kinds() == 0 ? "(empty)" : "");
        }
        drawn_ = bag.changes();
    }

    uint32_t drawn_ = ~0u; // the bag's changes() when the rows were last filled
    bool inventoryOpen_ = false;
};
