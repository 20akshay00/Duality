// The lobby (scenes/lobby.scene.json): host or join a game over local wireless, see who is in it, and
// start it on every console, or play the computer alone. From the engine's template (Templates > Local
// play > Lobby), with the row for the computer added.
//
// Set the Session node's gameScene to the scene to play, and open this scene from the game's menu, or
// make it the start scene. When the game is over, every console can come back with
// tree()->changeScene("lobby"), which leaves the session. The game's scene should come back too when
// its own LocalSession emits `ended`: this lobby then says why.
//
// The rows are what there is to choose now: host or join, then the hosts found, then the players (who
// can't be chosen). Its parts are found by name: Session, Status, Cursor, Row0..N, Start and Back
// (Buttons, each with a Label "Text"). For more rows, copy the last one.

#pragma once

#include "duality/app.h"
#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/lockstep/local_session.h"
#include "duality/nodes/tree/scene_tree.h"

/// The lobby of a game played on several consoles: host or join, the players, and the start.
class Lobby : public Node2D
{
    DL_NODE(Lobby, Node2D)

public:
    static constexpr int MAX_ROWS = 16;

    void ready() override
    {
        session_ = getNode<LocalSession>("Session");
        status_ = getNode<Label>("Status");
        cursor_ = getNode<Sprite2D>("Cursor");
        start_ = getNode<Button>("Start");
        back_ = getNode<Button>("Back");
        for (Node &child : children())
            if (Button *button = child.as<Button>(); button && button != start_ && button != back_)
            {
                DL_ASSERT(rowCount_ < MAX_ROWS, "Lobby '%s': more than %d rows", name(), MAX_ROWS);
                rows_[rowCount_++] = button;
                button->pressed.connect<&Lobby::onRowPressed>(this);
            }
        start_->pressed.connect<&Lobby::onStartPressed>(this);
        back_->pressed.connect<&Lobby::onBackPressed>(this);
        session_->hostsChanged.connect<&Lobby::show>(this);
        session_->playersChanged.connect<&Lobby::show>(this);

        // Back from a game, or from one that ended: say why, and begin again.
        why_ = session_->endReason();
        session_->leave();
        show();
        rows_[0]->grabFocus();
    }

    void process() override
    {
        if (session_->state() == LocalSessionState::Ended)
        {
            why_ = session_->endReason();
            session_->leave();
        }
        if (input::pressed("ui_cancel") && session_->state() != LocalSessionState::Off)
            onBackPressed();
        if (session_->state() != shown_)
        {
            show();
            focusFirst();
        }
        const Control *focus = tree()->gui().focus();
        cursor_->visible = focus && focus->visible;
        if (focus)
            cursor_->position = focus->position - Vector2(focus->size.x / 2 + 6, 0);
    }

private:
    void setRow(int row, const char *text, bool canChoose)
    {
        Button &button = *rows_[row];
        button.visible = true;
        button.focusMode = canChoose ? FocusMode::All : FocusMode::None;
        button.getNode<Label>("Text")->setText(text);
    }

    // The rows and the text for where the session is now.
    void show()
    {
        shown_ = session_->state();
        for (int i = 0; i < rowCount_; i++)
            rows_[i]->visible = false;
        start_->visible = false;
        back_->visible = shown_ != LocalSessionState::Off;
        switch (shown_)
        {
        case LocalSessionState::Off:
        case LocalSessionState::Ended:
            setRow(0, "Host a game", true);
            setRow(1, "Join a game", true);
            setRow(2, "Play the computer", true);
            status_->setText(reason());
            break;
        case LocalSessionState::Searching:
            status_->setText(session_->hostCount() > 0 ? "Choose a game." : "Looking for games...");
            for (int i = 0; i < rowCount_ && i < session_->hostCount(); i++)
            {
                setRow(i, "", true);
                const int players = session_->hostPlayers(i);
                rows_[i]->getNode<Label>("Text")->format("%s, %d player%s", session_->hostName(i), players,
                                                         players == 1 ? "" : "s");
            }
            break;
        case LocalSessionState::Joining:
            status_->setText("Joining...");
            break;
        case LocalSessionState::Lobby:
            for (int i = 0; i < rowCount_ && i < session_->playerCount(); i++)
                setRow(i, session_->playerName(i), false);
            start_->visible = session_->isHost() && session_->playerCount() > 1;
            status_->setText(!session_->isHost()  ? "Waiting for the host to start."
                             : start_->visible    ? "Start when everyone is here."
                                                  : "Waiting for players...");
            break;
        case LocalSessionState::Starting:
        case LocalSessionState::Playing:
            break;
        }
        const Control *focus = tree()->gui().focus();
        if (!focus || !focus->visible || focus->focusMode == FocusMode::None || onlyBack_)
            focusFirst();
    }

    void focusFirst()
    {
        // Back only while there is nothing else: the first host found, or Start, then takes the focus.
        onlyBack_ = false;
        if (start_->visible)
            start_->grabFocus();
        else if (rows_[0]->visible && rows_[0]->focusMode == FocusMode::All)
            rows_[0]->grabFocus();
        else
        {
            back_->grabFocus();
            onlyBack_ = true;
        }
    }

    const char *reason() const
    {
        switch (why_)
        {
        case LocalSessionEnd::Unavailable:
            return "This console can't play over local wireless.";
        case LocalSessionEnd::Refused:
            return "That game is full or has started.";
        case LocalSessionEnd::HostLost:
            return "The host has left.";
        case LocalSessionEnd::Dropped:
            return "The connection was lost.";
        case LocalSessionEnd::None:
            break;
        }
        return "";
    }

    void onRowPressed()
    {
        int row = 0; // a pressed button has the focus
        while (row < rowCount_ - 1 && rows_[row] != tree()->gui().focus())
            row++;
        if (session_->state() == LocalSessionState::Searching)
            session_->joinGame(row);
        else if (session_->state() == LocalSessionState::Off)
        {
            why_ = LocalSessionEnd::None;
            if (row == 0)
                session_->hostGame();
            else if (row == 1)
                session_->searchGames();
            else
                app::stage().changeScene("match", Transition::fade(12));
        }
    }

    void onStartPressed() { session_->startGame(); }

    void onBackPressed()
    {
        why_ = LocalSessionEnd::None;
        session_->leave();
    }

    LocalSession *session_ = nullptr;
    Label *status_ = nullptr;
    Sprite2D *cursor_ = nullptr;
    Button *rows_[MAX_ROWS] = {};
    int rowCount_ = 0;
    bool onlyBack_ = false;
    Button *start_ = nullptr, *back_ = nullptr;
    LocalSessionState shown_ = LocalSessionState::Off;
    LocalSessionEnd why_ = LocalSessionEnd::None;
};
