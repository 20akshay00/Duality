#pragma once

#include "high_score.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

/// The game-over screen: shows the score and starts a new game on Start or a tap.
class GameOver : public Node2D
{
    DL_NODE(GameOver, Node2D)

public:
    /// Shows the score of the game that ended.
    NodeRef<Label> scoreLabel;
    /// Shows the best score.
    NodeRef<Label> bestLabel;

    void ready() override
    {
        scoreLabel->format("You caught %d", lastScore);
        if (lastScore > 0 && lastScore == highScore.best)
            bestLabel->setText("A new best!");
        else
            bestLabel->format("Best %d", highScore.best);
    }

    void process() override
    {
        if (input::pressed("again") || input::touch().pressed)
            tree()->changeScene("play", Transition::fade(20));
    }
};
