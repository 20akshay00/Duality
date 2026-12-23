#pragma once

#include "best_time.h"
#include "courtyard.h"

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/texture_button.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/timer.h"

/// The bottom screen: the lanterns lit, the time, the best time, and the flare button, which reaches
/// the courtyard on the top screen.
class Hud : public Node2D
{
    DL_NODE(Hud, Node2D)

public:
    /// Shows the lanterns lit so far.
    NodeRef<Label> lanternsLabel;
    /// Shows the time taken so far.
    NodeRef<Label> timeLabel;
    /// Shows the best time.
    NodeRef<Label> bestLabel;
    /// The flare button, disabled while it cools down.
    NodeRef<TextureButton> flareButton;
    /// A one-shot timer: how long the button stays disabled after a flare.
    NodeRef<Timer> cooldown;

    void process() override
    {
        if (input::pressed("flare"))
            flareButton->press(); // A works as the button too
        Courtyard *game = courtyard();
        if (game == nullptr)
            return;
        lanternsLabel->format("Lanterns %d / %d", game->lanternsLit(), game->lanternCount);
        showTime(*timeLabel, "Time", game->framesTaken());
        if (bestTime.frames > 0)
            showTime(*bestLabel, "Best", bestTime.frames);
    }

    /// Connected to the flare button's `pressed`.
    void onFlarePressed()
    {
        if (Courtyard *game = courtyard())
            game->flare();
        flareButton->disabled = true;
        cooldown->start();
    }

    /// Connected to the cooldown's `timeout`.
    void onCooledDown(Timer &)
    {
        flareButton->disabled = false;
    }

private:
    /// The courtyard is the root of the scene on the top screen, in the other engine's tree.
    static Courtyard *courtyard()
    {
        Node *root = app::stage().tree(Screen::Top).root();
        return root ? root->as<Courtyard>() : nullptr;
    }

    static void showTime(Label &label, const char *what, int frames)
    {
        const int tenths = frames / 6; // 60 frames a second
        label.format("%s %d.%d s", what, tenths / 10, tenths % 10);
    }
};
