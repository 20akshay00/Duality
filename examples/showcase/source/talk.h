// Talk (scenes/talk.scene.json, the top screen on the 3D recipe): the dialogue system
// (docs/dialogue-plan.md). A DialogueRunner plays dialogue/talk.ink; this script is the view: the
// line reveals in a box drawn by a NinePatchRect, the choices replace it, and the speaker's name
// (the line's `#speaker` tag) shows in a bubble, a second NinePatchRect riding a ScreenAnchor2D
// over a box walking to and fro in 3D. The bubble grows and shrinks so its edges repeat at many
// sizes. Y: the rest of the line, or the next one, or the choice. Up/Down: choose. Start: hub.
// L switches the language (with the menu below, both handle it): the story starts again in the new one
// (dialogue/talk.fr.ink in French).

#pragma once

#include "language.h"
#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/dialogue/dialogue_runner.h"
#include "duality/nodes/gui/nine_patch_rect.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

#include <cstdio>

/// Shows the story's lines and choices, walks the speaker and grows the bubble.
class Talk : public Node2D
{
    DL_NODE(Talk, Node2D)

public:
    /// The one speaking: walks to and fro.
    NodeRef<MeshInstance3D> speaker;
    /// The bubble's frame: grows and shrinks.
    NodeRef<NinePatchRect> bubble;
    /// The box's text: the line, or the choices.
    NodeRef<RichTextLabel> line;
    /// The bubble's text: who speaks.
    NodeRef<Label> speakerName;
    /// Plays the story.
    NodeRef<DialogueRunner> story;

    void ready() override
    {
        setLook(rgb15(1, 1, 5));
        Tween &walk = createTween().setLoops();
        walk.tweenProperty(*speaker, "position", Vector3{2, 0, -2}, 120).setTrans(Trans::Sine).setEase(Ease::InOut);
        walk.tweenProperty(*speaker, "position", Vector3{-2, 0, -4}, 120).setTrans(Trans::Sine).setEase(Ease::InOut);
        Tween &grow = createTween().setLoops();
        grow.tweenProperty(*bubble, "size", Vector2{96, 40}, 50);
        grow.tweenProperty(*bubble, "size", Vector2{32, 24}, 50);

        story->lineShown.connect<&Talk::showLine>(this);
        story->choicesOffered.connect<&Talk::showChoices>(this);
        story->ended.connect<&Talk::storyEnded>(this);
        story->start("start");
    }

    /// The language changed: the story again, from the start, in the new language.
    void onLanguageChanged() override
    {
        story->reloadStory();
        choices_ = 0;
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
        speaker->rotation.y = (speaker->rotation.y + 200) & 0x7FFF;
        if (choices_ > 0)
        {
            if (input::pressed("move_up") || input::pressed("move_down"))
            {
                selected_ = (selected_ + (input::pressed("move_up") ? choices_ - 1 : 1)) % choices_;
                listChoices();
            }
            if (input::pressed("talk_next"))
            {
                choices_ = 0;
                story->choose(selected_);
            }
            return;
        }
        if (!input::pressed("talk_next"))
            return;
        if (line->isRevealing())
            line->skipReveal();
        else if (ended_)
        {
            ended_ = false;
            story->start("start");
        }
        else
            story->advance();
    }

private:
    void showLine(const char *text)
    {
        line->setText(text);
        const char *who = story->tag("speaker");
        speakerName->setText(who ? who : "");
    }

    void showChoices(int count)
    {
        choices_ = count;
        selected_ = 0;
        listChoices();
    }

    // The choices, one a line, the selected one marked.
    void listChoices()
    {
        char text[200];
        int at = 0;
        for (int i = 0; i < choices_ && at < int(sizeof text); i++)
            at += std::snprintf(text + at, sizeof text - size_t(at), "%s%s\n", i == selected_ ? "> " : "  ",
                                story->choiceText(i));
        line->setText(text);
        line->skipReveal();
    }

    void storyEnded() { ended_ = true; }

    int choices_ = 0;  // choices on offer (0: none)
    int selected_ = 0; // the marked one
    bool ended_ = false;
};
