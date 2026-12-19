// The dialogue box (scenes/dialogue_box.scene.json): a view of a DialogueRunner for the bottom
// screen, copied into the game by the editor (Project > Add Dialogue View) and then the game's own
// to restyle. It shows each line in a frame with the speaker's name and portrait, and offers the
// story's choices as buttons. A line whose speaker has a SpeechBubble goes to the bubble instead.
//
// Its parts are found by name: NamePlate/Name, Portraits, Line, More, TapArea and
// Choices/Choice0..N (each a Button with a Label child "Text"). Add a portrait as a Sprite2D under
// Portraits named after the `#portrait` (or `#speaker`) tag, compared without case: `#speaker: guide`
// shows Portraits/Guide. Add a choice row by copying Choice3 one row lower.

#pragma once

#include "duality/app.h"
#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/dialogue/dialogue_runner.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/control.h"
#include "duality/nodes/tree/tween.h"

#include <cctype>
#include <cstdio>

/// The bottom screen's dialogue box: a story's lines with name and portrait, and its choices as buttons.
class DialogueBox : public Node2D
{
    DL_NODE(DialogueBox, Node2D)

public:
    /// The story shown: its DialogueRunner may be in this scene or in the other screen's.
    /// @story
    const char *story = "";
    /// The action that shows the rest of a line, then the next line. A tap on the box does the same.
    const char *advanceAction = "ui_accept";

    static constexpr int MAX_CHOICES = 8;

    void ready() override
    {
        namePlate_ = getNode<Node2D>("NamePlate");
        speakerName_ = getNode<Label>("NamePlate/Name");
        portraits_ = getNode<Node2D>("Portraits");
        line_ = getNode<RichTextLabel>("Line");
        more_ = getNode<Node2D>("More");
        tapArea_ = getNode<Control>("TapArea");
        Node2D *choices = getNode<Node2D>("Choices");
        for (Node &row : choices->children())
        {
            DL_ASSERT(choiceCount_ < MAX_CHOICES, "DialogueBox '%s': more than %d choice rows", name(), MAX_CHOICES);
            choices_[choiceCount_] = choices->getNode<Button>(row.name());
            choices_[choiceCount_]->pressed.connect<&DialogueBox::onChosen>(this);
            choiceCount_++;
        }
        lineX_ = line_->position.x;
        lineWidth_ = line_->width;
        tapArea_->touched.connect<&DialogueBox::onTap>(this);

        // The "more" arrow bobs while it shows.
        Tween &bob = createTween().setLoops();
        bob.tweenProperty(*more_, "position", more_->position + Vector2{0, 2}, 15);
        bob.tweenProperty(*more_, "position", more_->position, 15);

        visible = false; // until the story's first line
    }

    void process() override
    {
        // The runner may be in the other screen's scene, which loads in step with this one.
        DialogueRunner *runner = DialogueRunner::playing(story);
        if (runner != runner_)
            listenTo(runner);
        more_->visible = showingLine_ && !line_->isRevealing();
        if (fresh_) // the press that brought this line (a choice's A) doesn't also skip it
        {
            fresh_ = false;
            return;
        }
        if (showingLine_ && input::pressed(input::Action::named(advanceAction)))
            onTap();
    }

private:
    void listenTo(DialogueRunner *runner)
    {
        runner_ = runner;
        showingLine_ = false;
        visible = false;
        if (!runner)
            return;
        runner->lineShown.connect<&DialogueBox::showLine>(this);
        runner->choicesOffered.connect<&DialogueBox::showChoices>(this);
        runner->ended.connect<&DialogueBox::storyEnded>(this);
        // Joining a story already under way: show where it is.
        if (runner->choiceCount() > 0)
            showChoices(runner->choiceCount());
        else if (runner->isRunning() && runner->line()[0])
            showLine(runner->line());
    }

    void showLine(const char *text)
    {
        setChoicesShown(0);
        const char *who = runner_->tag("speaker");
        if (bubbleSpeaks(who))
        {
            showingLine_ = false;
            visible = false;
            return;
        }
        visible = true;
        showingLine_ = true;
        fresh_ = true;
        namePlate_->visible = who && who[0];
        speakerName_->setText(who ? who : "");
        const char *face = runner_->tag("portrait");
        const bool hasPortrait = showPortrait(face ? face : who);
        // Without a portrait the line takes its room.
        line_->position.x = hasPortrait ? lineX_ : fx12(NO_PORTRAIT_X);
        line_->width = hasPortrait ? lineWidth_ : lineWidth_ + lineX_.toInt() - NO_PORTRAIT_X;
        line_->visible = true;
        line_->setText(text);
    }

    void showChoices(int count)
    {
        DL_ASSERT(count <= choiceCount_,
                  "DialogueBox '%s': the story offers %d choices, the box has %d rows (copy a row under Choices)",
                  name(), count, choiceCount_);
        visible = true;
        showingLine_ = false;
        line_->visible = false;
        namePlate_->visible = false;
        showPortrait(nullptr);
        setChoicesShown(count);
        for (int i = 0; i < count; i++)
            choices_[i]->getNode<Label>("Text")->setText(runner_->choiceText(i));
        choices_[0]->grabFocus();
    }

    void storyEnded()
    {
        showingLine_ = false;
        visible = false;
    }

    void onTap()
    {
        if (!showingLine_)
            return;
        if (line_->isRevealing())
            line_->skipReveal();
        else
            runner_->advance();
    }

    // A choice row was pressed: by A on the focused row, or by a tap, which focuses the row first.
    void onChosen()
    {
        for (int i = 0; i < choiceCount_; i++)
            if (choices_[i]->hasFocus())
            {
                setChoicesShown(0);
                fresh_ = true;
                runner_->choose(i);
                return;
            }
    }

    void setChoicesShown(int count)
    {
        for (int i = 0; i < choiceCount_; i++)
            choices_[i]->visible = i < count;
        tapArea_->visible = count == 0;
    }

    // Shows the portrait named `face` (case ignored), hides the others; false if there is none.
    bool showPortrait(const char *face)
    {
        bool shown = false;
        for (Node &child : portraits_->children())
        {
            Node2D *portrait = portraits_->getNode<Node2D>(child.name());
            portrait->visible = face && sameName(child.name(), face);
            shown = shown || portrait->visible;
        }
        return shown;
    }

    // Whether a SpeechBubble on either screen speaks for `who` (it joins the group "bubble:WHO").
    static bool bubbleSpeaks(const char *who)
    {
        if (!who || !who[0])
            return false;
        char group[48];
        std::snprintf(group, sizeof group, "bubble:%s", who);
        bool found = false;
        for (Screen screen : {Screen::Top, Screen::Bottom})
            app::stage().tree(screen).forEachInGroup(group, [&](Node &) { found = true; });
        return found;
    }

    static bool sameName(const char *a, const char *b)
    {
        for (; *a && *b; a++, b++)
            if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b)))
                return false;
        return *a == *b;
    }

    static constexpr int NO_PORTRAIT_X = 16; // the line's left end when no portrait shows

    DialogueRunner *runner_ = nullptr; // compared with DialogueRunner::playing() each frame, never read stale
    Node2D *namePlate_ = nullptr;
    Label *speakerName_ = nullptr;
    Node2D *portraits_ = nullptr;
    RichTextLabel *line_ = nullptr;
    Node2D *more_ = nullptr;
    Control *tapArea_ = nullptr;
    Button *choices_[MAX_CHOICES] = {};
    int choiceCount_ = 0;
    fx12 lineX_;
    int lineWidth_ = 0;
    bool showingLine_ = false; // a line is shown and waits for the player
    bool fresh_ = false;       // the line or choice arrived this frame
};
