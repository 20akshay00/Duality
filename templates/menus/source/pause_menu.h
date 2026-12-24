// The pause menu (scenes/pause_menu.scene.json): Resume, Options and Quit to title, copied into the game
// by the editor (Templates > Menus) and then the game's own to restyle. Instance it in a game scene. It is
// hidden until the player presses Start, then stops the game on both screens; Start, B or Resume goes on.
//
// Labels are drawn in front of everything, so the game's own Labels on this screen show through the menu.
// Put them under one node and set `hideWhilePaused` to it.
//
// Save the game in `quitChosen`, before the title opens. A game in two scenes, one a screen, sets
// `titleOtherScene` as well, or the other screen keeps the game's scene.
//
// Its parts are found by name: Window (a focus scope that runs only while the game is paused), Window/Page,
// which holds everything that hides while the options are open, Window/Page/Resume, Options and Quit
// (Buttons), and Window/OptionsMenu.

#pragma once

#include "options_menu.h"

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/object/node_ref.h"

/// The pause menu: opens on Start and stops the game, with Resume, Options and Quit to title.
class PauseMenu : public Node2D
{
    DL_NODE(PauseMenu, Node2D)

public:
    /// The action of input.json that opens and closes the menu; empty: the Start button.
    const char *pauseAction = "";
    /// The scene Quit opens, by name ("title"); empty: Quit only closes the menu and emits quitChosen.
    const char *titleScene = "";
    /// The scene Quit opens on the other screen; empty: that screen's scene stays.
    const char *titleOtherScene = "";
    /// Hidden while the menu is open: the parent of the game's Labels on this screen, which would show
    /// through it.
    NodeRef<Node2D> hideWhilePaused;

    /// The player chose Quit, before the title opens: save the game here.
    Signal<> quitChosen;

    void ready() override
    {
        window_ = getNode<Control>("Window");
        page_ = getNode<Node2D>("Window/Page");
        options_ = getNode<OptionsMenu>("Window/OptionsMenu");
        optionsEntry_ = getNode<Button>("Window/Page/Options");
        window_->cancelled.connect<&PauseMenu::onResume>(this);
        getNode<Button>("Window/Page/Resume")->pressed.connect<&PauseMenu::onResume>(this);
        getNode<Button>("Window/Page/Quit")->pressed.connect<&PauseMenu::onQuit>(this);
        optionsEntry_->pressed.connect<&PauseMenu::onOptions>(this);
        options_->closed.connect<&PauseMenu::onOptionsClosed>(this);
    }

    void process() override
    {
        // Start is also ui_accept, so the press may have pressed one of the menu's buttons already, before
        // this ran. Then it has done its work: without this, Start on Resume would pause again.
        const bool answered = answered_;
        answered_ = false;
        const bool pressed = pauseAction[0] ? input::pressed(input::Action::named(pauseAction))
                                            : input::pressed(input::Button::Start);
        if (!pressed || answered || options_->visible)
            return;
        if (window_->visible)
            close();
        else if (!app::stage().paused()) // paused by something else: its to end
            open();
    }

private:
    void open()
    {
        window_->visible = true;
        app::stage().setPaused(true);
        if (hideWhilePaused)
        {
            hudWasVisible_ = hideWhilePaused->visible;
            hideWhilePaused->visible = false;
        }
    }

    void close()
    {
        window_->visible = false;
        app::stage().setPaused(false);
        if (hideWhilePaused)
            hideWhilePaused->visible = hudWasVisible_;
    }

    void onResume()
    {
        answered_ = true;
        close();
    }

    void onQuit()
    {
        answered_ = true;
        quitChosen.emit();
        close();
        app::stage().setSlowMotion(1); // it belongs to the game, so it would last into the title
        if (titleScene[0])
            app::stage().changeScene(titleScene, Transition::fade(20));
        if (titleOtherScene[0])
            app::stage().changeScene(titleOtherScene, Transition::fade(20));
    }

    void onOptions()
    {
        answered_ = true;
        page_->visible = false;
        options_->visible = true;
    }

    void onOptionsClosed()
    {
        answered_ = true;
        page_->visible = true;
        optionsEntry_->grabFocus();
    }

    Control *window_ = nullptr;
    Node2D *page_ = nullptr;
    OptionsMenu *options_ = nullptr;
    Button *optionsEntry_ = nullptr;
    bool answered_ = false; // one of the menu's buttons was pressed this frame
    bool hudWasVisible_ = true;
};
