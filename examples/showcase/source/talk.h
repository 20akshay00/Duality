// Talk (scenes/talk.scene.json on the top screen, talk_box.scene.json below): the dialogue views
// (docs/dialogue-plan.md, D4). A DialogueRunner plays dialogue/talk.ink; the views copied from
// duality's templates show it: a SpeechBubble over a box walking in 3D takes the box's lines, and
// the DialogueBox on the bottom screen takes the others and the choices. This script only walks the
// speaker, loads the box's scene and starts the story again after it ends. The story's potion goes
// into the satchel scene's bag (source/satchel.h; ink's give_item, F10b). A: next, Up/Down + A or
// a tap: choose, Start: hub.
// L switches the language (with the menu below, both handle it): the story starts again in the new one
// (dialogue/talk.fr.ink in French). The story counts the potions asked for in the flag potions_asked
// (F15, data/flags.json): X saves it with the satchel, Y loads it back, and potionsAsked shows what C++
// reads (replays/talk_flags.txt).

#pragma once

#include "language.h"
#include "look.h"
#include "satchel.h"

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/dialogue/dialogue_runner.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"
#include "duality/save/save.h"
#include "tables.h"

/// Walks the speaker, puts the dialogue box below, and plays the story again after it ends.
class Talk : public Node2D
{
    DL_NODE(Talk, Node2D)

public:
    /// The one speaking in the bubble: walks to and fro.
    NodeRef<MeshInstance3D> speaker;
    /// Plays the story.
    NodeRef<DialogueRunner> story;

    /// How many potions the story was asked for, as the saved flag says (--print .:potionsAsked).
    int potionsAsked = 0;

    void ready() override
    {
        setLook(rgb15(1, 1, 5));
        app::stage().changeScene("talk_box", Screen::Bottom);
        Tween &walk = createTween().setLoops();
        walk.tweenProperty(*speaker, "position", Vector3{2, 0, -2}, 120).setTrans(Trans::Sine).setEase(Ease::InOut);
        walk.tweenProperty(*speaker, "position", Vector3{-2, 0, -4}, 120).setTrans(Trans::Sine).setEase(Ease::InOut);
        story->ended.connect<&Talk::storyEnded>(this);
        story->useItemBag(satchelSave.items); // give_item("potion", 1) in talk.ink
        DialogueRunner::useGameFlags(satchelSave.flags); // add_flag("potions_asked", 1)
        story->start("start");
    }

    /// The language changed: the story again, from the start, in the new language.
    void onLanguageChanged() override
    {
        story->reloadStory();
        ended_ = false;
        story->start("start");
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        switchLanguageOnL();
        if (input::pressed("save_progress"))
            save::store(satchelSave, "satchel");
        if (input::pressed("load_progress"))
            save::load(satchelSave, "satchel");
        potionsAsked = satchelSave.flags.get(tables::flags::potions_asked);
        speaker->rotation.y = (speaker->rotation.y + 200) & 0x7FFF;
        if (ended_ && input::pressed("ui_accept"))
        {
            ended_ = false;
            story->start("start");
        }
    }

private:
    void storyEnded() { ended_ = true; }

    bool ended_ = false; // the story ended; A starts it again
};
