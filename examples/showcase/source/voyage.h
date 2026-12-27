// Voyage (scenes/voyage.scene.json, the bottom screen; opened from the harbour): a boat sails a mile every
// half second. Start opens the pause menu of the editor's Templates > Menus (E3). Quit saves the miles in
// the slot chosen at the harbour. The log's line appears at the options' text speed.

#pragma once

#include "game_options.h"
#include "look.h"
#include "pause_menu.h"
#include "voyage_save.h"

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/object/node_ref.h"

/// The voyage: counts miles, and saves them when the player quits.
class Voyage : public Node2D
{
    DL_NODE(Voyage, Node2D)

public:
    /// The boat.
    NodeRef<Sprite2D> boat;
    /// The count of miles.
    NodeRef<Label> distance;
    /// The ship's log.
    NodeRef<RichTextLabel> log;
    /// The pause menu.
    NodeRef<PauseMenu> pause;

    /// Miles sailed, for replays (--print .:miles).
    int miles = 0;

    void ready() override
    {
        setLook(rgb15(2, 8, 16));
        miles = voyageSave.miles;
        distance->format("%d miles", miles);
        pause->quitChosen.connect<&Voyage::onQuit>(this);
        writeLog();
    }

    void process() override
    {
        frames_++;
        const int across = frames_ % 288;
        boat->position.x = fx12(across - 16);
        if (frames_ % 30 != 0)
            return;
        distance->format("%d miles", ++miles);
        if (miles % 10 == 0)
            writeLog();
    }

private:
    void writeLog()
    {
        log->revealSpeed = gameOptions.revealSpeed();
        log->setText(miles % 20 == 0 ? "Fair wind from the west." : "Gulls again. Land is near.");
    }

    void onQuit()
    {
        voyageSave.miles = miles;
        save::store(voyageSave, voyageSlot);
    }

    int frames_ = 0;
};
