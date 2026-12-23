#pragma once

#include "best_time.h"
#include "lamplighter.h"
#include "lantern.h"
#include "wisp.h"

#include "duality/app.h"
#include "duality/audio/audio.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/save/save.h"

/// The game on the top screen: counts the lanterns picked up and the time taken, flares on request,
/// and ends when all are lit or the wisp catches the lamplighter.
class Courtyard : public Node3D
{
    DL_NODE(Courtyard, Node3D)

public:
    /// The player.
    NodeRef<Lamplighter> lamplighter;
    /// The wisp.
    NodeRef<Wisp> wisp;
    /// How many lanterns there are to pick up.
    int lanternCount = 5;
    /// How near the wisp must be for a flare to push it back, in metres.
    /// @range 0 10 0.25
    fx12 flareReach = 3;

    void ready() override
    {
        save::load(bestTime); // with no save yet, bestTime keeps its defaults
    }

    void process() override
    {
        if (!over_)
            frames_++;
    }

    /// Connected to each lantern's `collected`.
    void lanternCollected(Lantern &)
    {
        lit_++;
        if (lit_ == lanternCount)
            end(true);
    }

    /// Connected to the wisp's `caughtPlayer`.
    void wispCaught()
    {
        end(false);
    }

    /// Called by the flare button on the other screen: the lamplighter raises its lantern, and a wisp
    /// within `flareReach` is pushed back.
    void flare()
    {
        if (over_ || !lamplighter)
            return;
        lamplighter->flare();
        if (wisp && (wisp->globalPosition() - lamplighter->globalPosition()).length() < flareReach)
            wisp->flare();
    }

    /// Lanterns picked up so far.
    int lanternsLit() const { return lit_; }
    /// Frames since the game started (60 a second).
    int framesTaken() const { return frames_; }

private:
    void end(bool won)
    {
        if (over_)
            return;
        over_ = true;
        lastWon = won;
        lastFrames = frames_;
        audio::play(won ? "lit" : "caught");
        if (won && (bestTime.frames == 0 || frames_ < bestTime.frames))
        {
            bestTime.frames = frames_;
            save::store(bestTime);
        }
        app::stage().changeScene("end", Transition::fade(40));
    }

    int lit_ = 0;
    int frames_ = 0;
    bool over_ = false;
};
