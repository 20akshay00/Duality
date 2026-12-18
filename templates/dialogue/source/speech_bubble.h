// The speech bubble (scenes/speech_bubble.scene.json): a view of a DialogueRunner that shows one
// speaker's lines over its head, 2D or 3D, copied into the game by the editor (Project > Add
// Dialogue View) and then the game's own to restyle. Lines whose `#speaker` tag is this bubble's
// `speaker` show here, sized to the text; a DialogueBox shows the others, and the choices.
//
// The root rides its `target` (a ScreenAnchor2D). Its parts, under Body: Frame (a NinePatchRect
// sized to the line), Tail and Line. One bubble per speaker; the speaker's name is the tag's value.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/dialogue/dialogue_runner.h"
#include "duality/nodes/gui/nine_patch_rect.h"
#include "duality/nodes/gui/screen_anchor2d.h"

#include <cstdio>
#include <cstring>

/// A speech bubble over one speaker: shows the lines whose `#speaker` tag names it.
class SpeechBubble : public ScreenAnchor2D
{
    DL_NODE(SpeechBubble, ScreenAnchor2D)

public:
    /// The story shown: its DialogueRunner may be in this scene or in the other screen's.
    /// @story
    const char *story = "";
    /// Whose lines show here: the value of the line's `#speaker` tag (`#speaker: guide` is "guide").
    const char *speaker = "";
    /// The action that shows the rest of a line, then the next line.
    const char *advanceAction = "ui_accept";
    /// A tap anywhere on the touch screen also shows the rest of a line, then the next.
    bool tapToAdvance = true;

    void onEnterTree() override
    {
        // A DialogueBox on either screen asks this group whether a bubble takes the line.
        char group[48];
        std::snprintf(group, sizeof group, "bubble:%s", speaker);
        addToGroup(group);
    }

    void ready() override
    {
        body_ = getNode<Node2D>("Body");
        frame_ = getNode<NinePatchRect>("Body/Frame");
        tail_ = getNode<Node2D>("Body/Tail");
        line_ = getNode<RichTextLabel>("Body/Line");
        body_->visible = false;
    }

    void process() override
    {
        DialogueRunner *runner = DialogueRunner::playing(story);
        if (runner != runner_)
            listenTo(runner);
        if (fresh_) // the press that brought this line (a choice's A) doesn't also skip it
        {
            fresh_ = false;
            return;
        }
        if (!showingLine_)
            return;
        if (input::pressed(input::Action::named(advanceAction)) || (tapToAdvance && input::touch().pressed))
        {
            if (line_->isRevealing())
                line_->skipReveal();
            else
                runner_->advance();
        }
    }

private:
    void listenTo(DialogueRunner *runner)
    {
        runner_ = runner;
        showingLine_ = false;
        body_->visible = false;
        if (!runner)
            return;
        runner->lineShown.connect<&SpeechBubble::showLine>(this);
        runner->choicesOffered.connect<&SpeechBubble::waitForChoice>(this);
        runner->ended.connect<&SpeechBubble::storyEnded>(this);
        if (runner->isRunning() && runner->choiceCount() == 0 && runner->line()[0])
            showLine(runner->line());
    }

    void showLine(const char *text)
    {
        const char *who = runner_->tag("speaker");
        showingLine_ = who && std::strcmp(who, speaker) == 0;
        body_->visible = showingLine_;
        if (!showingLine_)
            return;
        fresh_ = true;
        line_->setText(text);
        // The frame fits the whole line before it reveals; its sides are whole 8-pixel pieces.
        const Vector2 textSize = line_->textSize();
        const int width = roundUp8(textSize.x.toInt() + 2 * PADDING_X, 32);
        const int height = roundUp8(textSize.y.toInt() + 2 * PADDING_Y, 24);
        frame_->size = Vector2{width, height};
        line_->position = Vector2{-line_->width / 2, -textSize.y.toInt() / 2};
        // The bubble grows upwards from the anchor, its tail pointing down at the speaker.
        body_->position = Vector2{0, -height / 2};
        tail_->position = Vector2{0, height / 2 + 3};
        screenMargin = Vector2{width / 2 + 2, height + 8};
    }

    // The bubble keeps the question showing while the box offers the choices.
    void waitForChoice(int) { showingLine_ = false; }

    void storyEnded()
    {
        showingLine_ = false;
        body_->visible = false;
    }

    static int roundUp8(int pixels, int least) { return pixels < least ? least : (pixels + 7) & ~7; }

    static constexpr int PADDING_X = 8, PADDING_Y = 6; // the frame's border and some air

    DialogueRunner *runner_ = nullptr; // compared with DialogueRunner::playing() each frame
    Node2D *body_ = nullptr;
    NinePatchRect *frame_ = nullptr;
    Node2D *tail_ = nullptr;
    RichTextLabel *line_ = nullptr;
    bool showingLine_ = false;
    bool fresh_ = false;
};
