// Match (scenes/match.scene.json): the rules. It serves the puck, counts the goals and ends the game. All
// of it runs alike on both consoles, from both players' input; what a console shows its own player is in
// pond_view.h.

#pragma once

#include "puck.h"

#include "duality/app.h"
#include "duality/core/input/player_input.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/lockstep/local_session.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/timer.h"

/// Where a match is.
enum class MatchPhase
{
    /// The puck is on the ice.
    Playing,
    /// A goal was scored, and the next puck is on its way.
    Goal,
    /// A player has won.
    Over,
};

/// The rules of a match between two players.
class Match : public Node2D
{
    DL_NODE(Match, Node2D)

public:
    /// The puck.
    NodeRef<Puck> puck;
    /// Runs from a goal to the next puck.
    NodeRef<Timer> pause;
    /// The session with the other console; off in a match against the computer.
    NodeRef<LocalSession> session;
    /// The goals that win the match.
    /// @range 1 9
    int goalsToWin = 7;

    /// Where the match is.
    MatchPhase phase = MatchPhase::Playing;
    /// Player 0's goals.
    int goals0 = 0;
    /// Player 1's goals.
    int goals1 = 0;
    /// Who scored last: 0 or 1.
    int lastScorer = 0;

    void ready() override
    {
        pause->timeout.connect<&Match::onPauseOver>(this);
        session->ended.connect<&Match::toLobby>(this);
        puck->place(centre());
    }

    void process() override
    {
        // Either player's console may ask, and both go: they read the same input on the same frame.
        if (anyPressed("leave"))
            toLobby();
        if (phase == MatchPhase::Playing)
        {
            if (puck->position.y < table::GOAL_LINE - 4)
                score(0);
            else if (puck->position.y > table::HEIGHT - table::GOAL_LINE + 4)
                score(1);
        }
        else if (phase == MatchPhase::Over && anyPressed("again"))
        {
            goals0 = goals1 = 0;
            phase = MatchPhase::Playing;
            puck->place(centre());
        }
    }

private:
    static bool anyPressed(input::Action action)
    {
        return input::player(0).pressed(action) || input::player(1).pressed(action);
    }

    // The lobby leaves the session, and says why if it ended by itself.
    void toLobby() { app::stage().changeScenes("title", "lobby", Transition::fade(12)); }

    static Vector2 centre() { return {table::WIDTH / 2, table::MIDDLE}; }

    void score(int player)
    {
        lastScorer = player;
        const int goals = player == 0 ? ++goals0 : ++goals1;
        puck->inPlay = false;
        puck->velocity = {};
        phase = goals >= goalsToWin ? MatchPhase::Over : MatchPhase::Goal;
        if (phase == MatchPhase::Goal)
            pause->start();
    }

    // The puck goes to whoever let the goal in.
    void onPauseOver(Timer &)
    {
        phase = MatchPhase::Playing;
        puck->place(centre() + Vector2{0, lastScorer == 0 ? -50 : 50});
    }
};
