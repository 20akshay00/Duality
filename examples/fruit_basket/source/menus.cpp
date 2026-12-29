// Catcher's menus (step 8e): the title screen and the credits. Both are scene
// files with Buttons (nodes/gui/button.h); these nodes only react to them.
//
//   scenes/title.scene.json     the logo (dropped in by a tween), Play and Credits
//   scenes/credits.scene.json   who made the sounds and the font; Back
//   scenes/name.scene.json      the on-screen keyboard for the name kept with the best score
//
// Play closes an iris on the Play button into the game; Credits and Back wipe
// across. B (ui_cancel) also leaves the credits.

#include "duality/app.h"
#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/keyboard.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"
#include "duality/platform/os.h"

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
            debug::log("fruit_basket: save %s, owner \"%s\"", save::resultName(r), os::userName());
            loaded = true;
            // No save yet: the record goes to the console's owner (os.h; "" for a
            // name the fonts can't show, and then "PLAYER" stays). The format is
            // a precision, not "%s": the compiler then knows the copy can't overflow.
            if (r != save::Result::Loaded && r != save::Result::Recovered && *os::userName())
                std::snprintf(progress.name, sizeof progress.name, "%.12s", os::userName());
        }
        if (progress.games > 0)
            record->format("Best %d by %s   Games %d", progress.best, progress.name, progress.games);
        else
            record->setText(save::available() ? "" : "(no SD card: scores aren't saved)");

        const Vector2 place = logo->position;
        logo->position.y = -40;
        createTween().tweenProperty(*logo, "position", place, 50).setTrans(Trans::Bounce).setEase(Ease::Out);

        const Vector2 top = apple->position;
        Tween &bob = createTween().setLoops().setTrans(Trans::Sine).setEase(Ease::InOut);
        bob.tweenProperty(*apple, "position", top + Vector2{0, -4}, 40);
        bob.tweenProperty(*apple, "position", top, 40);
    }

    void onPlay() { tree()->changeScene("catcher", Transition::iris(40, play->globalPosition())); }
    void onCredits() { tree()->changeScene("credits", Transition::wipe(24, Side::Right)); }
    void onName() { tree()->changeScene("name", Transition::fade(15)); }
};

DL_TYPE(Title, DL_FIELD(logo), DL_FIELD(apple), DL_FIELD(play), DL_FIELD(record), DL_METHOD(onPlay),
        DL_METHOD(onCredits), DL_METHOD(onName));

// The name kept with the best score, typed on the on-screen keyboard (docs/learning/keyboard.html).
class NameEntry : public Node2D
{
    DL_NODE(NameEntry, Node2D)

public:
    NodeRef<Keyboard> keyboard;

    void ready() override
    {
        setCatcherLook();
        keyboard->setText(progress.name);
    }

    void onSubmitted()
    {
        if (keyboard->text()[0])
        {
            // At most 12 characters (the keyboard's maxLength), always terminated.
            const char *typed = keyboard->text();
            size_t n = 0;
            for (; typed[n] && n < sizeof progress.name - 1; n++)
                progress.name[n] = typed[n];
            progress.name[n] = '\0';
            save::store(progress);
        }
        leave();
    }
    void onCancelled() { leave(); }

private:
    void leave() { tree()->changeScene("title", Transition::fade(15)); }
};

DL_TYPE(NameEntry, DL_FIELD(keyboard), DL_METHOD(onSubmitted), DL_METHOD(onCancelled));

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

    void onBack() { tree()->changeScene("title", Transition::wipe(24, Side::Left)); }
};

DL_TYPE(Credits, DL_FIELD(back), DL_METHOD(onBack));
