// Encounter (scenes/encounter.scene.json, the bottom screen; not in the hub: `run pc encounter`):
// weighted data tables (F14b). A takes a step in the current area, which meets a monster drawn from
// the area's `encounters` (data/areas.json), or nothing; a monster met leaves loot drawn from its
// `loot` (data/monsters.json). R changes the area. Both draw from Random::game(): seeded from the clock
// in play, fixed in a replay, so replays/encounter_steps.txt meets the same monsters each run.

#pragma once

#include "look.h"
#include "tables.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"

/// The encounter scene: a step draws a monster from the area's table, then the monster's loot.
/// Counts for replays (--print .:met --print .:loot).
class Encounter : public Node2D
{
    DL_NODE(Encounter, Node2D)

public:
    /// The line naming the area.
    NodeRef<Label> area;
    /// The line saying what the last step met.
    NodeRef<Label> report;
    /// The line counting what was met so far.
    NodeRef<Label> tally;

    /// How many steps met a monster.
    int met = 0;
    /// How many monsters left loot.
    int loot = 0;

    void ready() override
    {
        setLook(rgb15(2, 8, 4));
        showArea();
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("change_area"))
        {
            areaIndex_ = (areaIndex_ + 1) % tables::areas::count();
            showArea();
        }
        if (input::pressed("battle_next"))
            step();
    }

private:
    void step()
    {
        steps_++;
        const tables::monsters::Row *monster = tables::areas::at(areaIndex_).encounters.pick();
        if (!monster)
        {
            report->format("Step %d: nothing here.", steps_);
            return;
        }
        met++;
        const tables::items::Row *drop = monster->loot.pick();
        loot += drop != nullptr;
        if (drop)
            report->format("Step %d: a %s (%d hp), drops %s.", steps_, monster->name, int(monster->hp), drop->name);
        else
            report->format("Step %d: a %s (%d hp).", steps_, monster->name, int(monster->hp));
        tally->format("Met %d in %d steps, %d with loot", met, steps_, loot);
    }

    void showArea() { area->format("%s", tables::areas::at(areaIndex_).name); }

    int areaIndex_ = 0;
    int steps_ = 0;
};
