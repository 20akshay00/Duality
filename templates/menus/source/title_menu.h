// The title screen's menu (scenes/title_menu.scene.json): Continue, Start and Options on the bottom
// screen, copied into the game by the editor (Templates > Menus) and then the game's own to restyle.
//
// Set `gameScene` and Start opens it. Continue shows only when there is a save, and opens the same scene;
// load the save in `continueChosen`, which comes first:
//
//     title->continueChosen.connect<&Game::onContinue>(this); // void onContinue() { save::load(progress); }
//     title->startChosen.connect<&Game::onStart>(this);       // void onStart() { progress = {}; }
//
// In a game with save slots (source/save_slots.h), leave `gameScene` empty and show the slots in both
// signals. Continue also shows when one of the numbered slots holds a save.
//
// Its parts are found by name: Page, which holds everything that hides while the options are open,
// Page/Entries/Continue, Start and Options (Buttons), and OptionsMenu.

#pragma once

#include "options_menu.h"

#include "duality/app.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/containers/v_box_container.h"

#include <cstdio>

/// The title screen's menu: Start, Continue when there is a save, and Options.
class TitleMenu : public Node2D
{
    DL_NODE(TitleMenu, Node2D)

public:
    /// The scene Start and Continue open, by name ("level1"); empty: the game opens it in the signals.
    const char *gameScene = "";
    /// The save slot Continue looks for. The slots of a save slots view (this name and 1 to 9) count too.
    const char *saveSlot = "save";

    /// The player chose Start, before gameScene opens: reset the game's progress here.
    Signal<> startChosen;
    /// The player chose Continue, before gameScene opens: load the save here.
    Signal<> continueChosen;

    void ready() override
    {
        page_ = getNode<Node2D>("Page");
        options_ = getNode<OptionsMenu>("OptionsMenu");
        optionsEntry_ = getNode<Button>("Page/Entries/Options");
        Button *resume = getNode<Button>("Page/Entries/Continue");
        resume->visible = anySave();
        if (resume->visible)
            resume->grabFocus(); // else Start's autofocus
        getNode<VBoxContainer>("Page/Entries")->queueSort();

        resume->pressed.connect<&TitleMenu::onContinue>(this);
        getNode<Button>("Page/Entries/Start")->pressed.connect<&TitleMenu::onStart>(this);
        optionsEntry_->pressed.connect<&TitleMenu::onOptions>(this);
        options_->closed.connect<&TitleMenu::onOptionsClosed>(this);
    }

private:
    bool anySave() const
    {
        if (save::exists(saveSlot))
            return true;
        for (int i = 1; i <= 9; i++)
        {
            char slot[33];
            std::snprintf(slot, sizeof slot, "%s%d", saveSlot, i);
            if (save::exists(slot))
                return true;
        }
        return false;
    }

    void onStart()
    {
        startChosen.emit();
        openGame();
    }

    void onContinue()
    {
        continueChosen.emit();
        openGame();
    }

    void openGame()
    {
        if (gameScene[0])
            app::stage().changeScene(gameScene, Transition::fade(20));
    }

    // Labels are drawn in front of everything, so the page hides while the options cover it.
    void onOptions()
    {
        page_->visible = false;
        options_->visible = true;
    }

    void onOptionsClosed()
    {
        page_->visible = true;
        optionsEntry_->grabFocus();
    }

    Node2D *page_ = nullptr;
    OptionsMenu *options_ = nullptr;
    Button *optionsEntry_ = nullptr;
};
