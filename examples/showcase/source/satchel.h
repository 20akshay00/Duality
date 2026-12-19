// Satchel (scenes/satchel.scene.json, the bottom screen; not in the hub: `run pc satchel`): an
// ItemBag (F10) filled from items.json's kinds. A picks up a potion (at most 9), X the old key (at
// most 1), Y a pebble; B drinks a potion. L saves the bag, R loads it back. One row per kind, in the
// order picked up; the bottom line says what the last press did.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/items/item_bag.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/save/save.h"

struct SatchelSave
{
    ItemBag<3> items;
};
DL_SAVE(SatchelSave, items)

inline SatchelSave satchelSave; // a global: it outlives the scene

/// The satchel: fills its rows from the bag when it changes; counts items for replays
/// (--print Satchel:held).
class Satchel : public Node2D
{
    DL_NODE(Satchel, Node2D)

public:
    /// The rows, one per kind of item held.
    NodeRef<Label> row1;
    NodeRef<Label> row2;
    NodeRef<Label> row3;
    /// The line saying what the last press did.
    NodeRef<Label> report;

    /// How many items the bag holds, of every kind.
    int held = 0;

    void ready() override { setLook(rgb15(6, 4, 2)); }

    void process() override
    {
        ItemBag<3> &bag = satchelSave.items;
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
            report->format("healed %d", items::find("potion")->value("heal"));
        if (input::pressed("save_bag"))
            report->format("save: %s", save::resultName(save::store(satchelSave, "satchel")));
        if (input::pressed("load_bag"))
            report->format("load: %s", save::resultName(save::load(satchelSave, "satchel")));

        if (bag.changes() != drawn_)
            showRows(bag);
    }

private:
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
};
