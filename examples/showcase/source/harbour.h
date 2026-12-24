// Harbour (scenes/harbour.scene.json, the bottom screen; not in the hub: `run pc harbour`): the title
// screen and the save slots of the editor's Templates > Menus (E3), joined. Start and Continue both show
// the slots, and a slot opens the voyage (voyage.h) with its save, or a new one.

#pragma once

#include "look.h"
#include "save_slots.h"
#include "title_menu.h"
#include "voyage_save.h"

#include "duality/nodes/object/node_ref.h"

#include <cstdio>

/// The voyage's title: opens the save slots, and the voyage from the slot chosen.
class Harbour : public Node2D
{
    DL_NODE(Harbour, Node2D)

public:
    /// The title screen's menu.
    NodeRef<TitleMenu> title;
    /// The save slots, hidden until Start or Continue.
    NodeRef<SaveSlots> slots;

    void ready() override
    {
        setLook(rgb15(1, 3, 8));
        title->startChosen.connect<&Harbour::openSlots>(this);
        title->continueChosen.connect<&Harbour::openSlots>(this);
        slots->slotShown.connect<&Harbour::onSlotShown>(this);
        slots->slotChosen.connect<&Harbour::onSlotChosen>(this);
        slots->closed.connect<&Harbour::onSlotsClosed>(this);
    }

private:
    void openSlots()
    {
        title->visible = false;
        slots->visible = true;
    }

    void onSlotsClosed() { title->visible = true; }

    void onSlotShown(const char *slot, Label &line)
    {
        VoyageSave saved;
        save::load(saved, slot);
        line.format("%d miles", saved.miles);
    }

    void onSlotChosen(const char *slot)
    {
        std::snprintf(voyageSlot, sizeof voyageSlot, "%s", slot);
        voyageSave = {}; // an empty slot starts from no miles
        save::load(voyageSave, voyageSlot);
        app::stage().changeScene("voyage", Transition::fade(16));
    }
};
