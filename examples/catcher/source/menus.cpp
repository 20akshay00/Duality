// Catcher's menus (step 8e): the title screen and the credits. Both are scene
// files with Buttons (nodes/gui/button.h); these nodes only react to them.
//
//   scenes/title.scene.json     the logo (dropped in by a tween), Play and Credits
//   scenes/credits.scene.json   who made the sounds and the font; Back
//
// Play closes an iris on the Play button into the game; Credits and Back wipe
// across. B (ui_cancel) also leaves the credits.

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/label.h"
#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

#include "source/look.h"
#include "source/progress.h"

#include <cstdio>

class Title : public Node2D
{
    DL_NODE(Title, Node2D)

public:
    NodeRef<Node2D> logo;   // dropped in from above the screen
    NodeRef<Node2D> apple;  // bobs over the name, forever
    NodeRef<Button> play;   // the iris closes on it
    NodeRef<Label> record;  // best score and games played (save data)

    void ready() override
    {
        setCatcherLook();

        // The save, once per session (later visits to the title keep what's in RAM).
        static bool loaded = false;
        if (!loaded)
        {
            const save::Result r = save::load(progress);
            std::printf("catcher: save %s\n", save::resultName(r));
            loaded = true;
        }
        if (progress.games > 0)
            record->format("Best %d   Games %d", progress.best, progress.games);
        else
            record->setText(save::available() ? "" : "(no SD card: scores aren't saved)");

        const Vec2 place = logo->position;
        logo->position.y = -40;
        createTween().tweenProperty(*logo, "position", place, 50).setTrans(Trans::Bounce).setEase(Ease::Out);

        const Vec2 top = apple->position;
        Tween &bob = createTween().setLoops().setTrans(Trans::Sine).setEase(Ease::InOut);
        bob.tweenProperty(*apple, "position", top + Vec2{0, -4}, 40);
        bob.tweenProperty(*apple, "position", top, 40);
    }

    void onPlay() { app::tree().changeScene("catcher", Transition::iris(40, play->globalPosition())); }
    void onCredits() { app::tree().changeScene("credits", Transition::wipe(24, Side::Right)); }
};

DL_TYPE(Title, DL_FIELD(logo), DL_FIELD(apple), DL_FIELD(play), DL_FIELD(record), DL_METHOD(onPlay),
        DL_METHOD(onCredits));

class Credits : public Node2D
{
    DL_NODE(Credits, Node2D)

public:
    NodeRef<Button> back;

    void ready() override { setCatcherLook(); }

    void process() override
    {
        if (input::pressed("ui_cancel"))
            back->press(); // as if Back were pressed: its sound, then onBack
    }

    void onBack() { app::tree().changeScene("title", Transition::wipe(24, Side::Left)); }
};

DL_TYPE(Credits, DL_FIELD(back), DL_METHOD(onBack));
