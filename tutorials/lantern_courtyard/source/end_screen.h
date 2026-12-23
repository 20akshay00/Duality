#pragma once

#include "best_time.h"

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"

/// The end of a game, on both screens: how it ended, the time and the best time; Start or A plays again.
class EndScreen : public Node2D
{
    DL_NODE(EndScreen, Node2D)

public:
    /// Says how the game ended.
    NodeRef<Label> titleLabel;
    /// Shows the time taken, or how many lanterns were lit.
    NodeRef<Label> timeLabel;
    /// Shows the best time.
    NodeRef<Label> bestLabel;

    void ready() override
    {
        titleLabel->setText(lastWon ? "All five lanterns lit" : "The wisp caught you");
        const int tenths = lastFrames / 6;
        if (lastWon)
            timeLabel->format("Time %d.%d s", tenths / 10, tenths % 10);
        else
            timeLabel->setText("Flare when the wisp comes near");
        const int best = bestTime.frames / 6;
        if (bestTime.frames > 0)
            bestLabel->format("Best %d.%d s", best / 10, best % 10);
        else
            bestLabel->setText("");
    }

    void process() override
    {
        if (input::pressed("again"))
            app::stage().changeScenes("play", "hud", Transition::fade(30));
    }
};
