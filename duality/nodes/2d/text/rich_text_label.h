// RichTextLabel: a Label for dialogue (docs/dialogue-plan.md, D2): text that wraps at a width,
// markup (colours, pauses, speed changes, events), and a reveal one character at a time.
//
//     { "name": "Line", "type": "RichTextLabel",
//       "props": { "position": [8, 270], "width": 240, "revealSpeed": 40,
//                  "text": "I [color=#ffd040]told[/color] you.[wait=0.5] Run!" } }
//
// The markup is baked into short codes by the PC tools (render/text/markup_codes.h), in scene files
// and ink stories alike: the DS never parses a tag. Text set from code is shown as it is.
//
// The lines are laid out before the reveal starts (render/text/text_lines.h), so a word never
// jumps to the next line halfway through. While revealing, each frame draws only the new
// characters into the label's tiles and uploads only the tile rows they touched.
#pragma once

#include "duality/core/memory/engine_limits.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/signal.h"
#include "duality/render/text/markup_codes.h"
#include "duality/render/text/text_lines.h"

/// Text for dialogue: it wraps at a width, takes markup, and can appear one character at a time.
///
/// Everything a `Label` has (font, colours, `align`, drawn on the text layer in front of everything),
/// plus lines: the text breaks at a newline and, with a `width`, before a word that would pass it.
/// `align` then places each line within the width.
///
/// Markup in the scene file's text, or in an ink story's lines:
///
///     I [color=#ffd040]told[/color] you.[wait=0.5] [speed=0.5]Run![/speed][event=shake]
///
/// `[color=#rrggbb]` or a name (white, black, gray, red, green, blue, yellow, gold, orange, purple,
/// cyan, pink) until `[/color]`; `[wait=S]` pauses the reveal S seconds (up to 60); `[speed=F]` times the
/// reveal speed by F (1/16 to 15) until `[/speed]`; `[event=name]` emits `revealEvent` with the name
/// when the reveal reaches it. Unknown tags are build errors. Text set from code isn't read for markup.
///
/// With a `revealSpeed`, new text appears one character at a time, from empty; `skipReveal()` shows
/// the rest at once (a button press during a line). `revealFinished` says when the line is all
/// shown, so a dialogue view knows when to wait for the player. Setting the same text again starts its
/// reveal again.
///
/// A text holds up to 255 bytes (Engine limits > Rich text length) and up to 16 lines; each markup colour
/// in it takes one of a few palette places (Engine limits > Markup colours, 3 by default).
class RichTextLabel : public Label
{
    DL_NODE(RichTextLabel, Label)

public:
    static constexpr int MAX_BYTES = DL_RICH_TEXT_LENGTH; // core/memory/engine_limits.h

    RichTextLabel() : Label(bytes_, MAX_BYTES) {}

    /// The width lines wrap at, in pixels, from the position; 0: lines break only at newlines, and
    /// `align` places them about the position.
    /// @range 0 256 1
    int width = 0;
    /// Pixels added between lines (negative: closer).
    /// @range -8 16 1
    int lineSpacing = 0;
    /// How fast new text appears, in characters per second; 0: all at once.
    /// @range 0 240 1
    int revealSpeed = 0;

    /// How many characters show (line breaks and markup don't count); -1: all of them. Setting it stops
    /// a reveal, so a tween can drive it instead.
    int visibleCharacters() const { return shown_; }
    void setVisibleCharacters(int count);

    /// Shows the rest of the text now. The events it skips over aren't emitted; `revealFinished` is.
    void skipReveal();
    /// Whether the text is still appearing.
    bool isRevealing() const { return revealing_; }
    /// The whole text's size in pixels once laid out, revealed or not: the widest line's ink, and the
    /// lines' height. A speech bubble sizes its frame from it.
    Vector2 textSize() const;

    /// Emitted for each character as it appears (not for spaces, nor when the text shows at once): a
    /// typing sound's cue.
    Signal<> characterRevealed;
    /// Emitted when the reveal reaches an `[event=name]` in the text, with the name.
    Signal<const char *> revealEvent;
    /// Emitted when the whole text is shown (at once, for a `revealSpeed` of 0).
    Signal<> revealFinished;

    label_text::TextBox textBox() const override;

protected:
    void engineProcess() override;
    void textChanged() override;

private:
    void finishReveal();

    char bytes_[MAX_BYTES + 1];
    // The layout label_text::update keeps for the text (worked out again when the text changes).
    mutable text_lines::TextLines lines_;

    // The reveal.
    int shown_ = -1;              // characters drawn; -1: all
    uint16_t cursor_ = 0;         // the next byte the reveal reads
    uint16_t waitFrames_ = 0;     // a [wait] still to wait out
    uint8_t speedSixteenths_ = 16; // a [speed]'s factor
    bool revealing_ = false;
    uint32_t progress_ = 0;       // in 1/960 of a character (60 frames x 16ths)
    uint32_t textGeneration_ = 0; // changes with the text: a handler may set new text mid-reveal
    char eventName_[markup::MAX_EVENT_NAME + 1] = "";
};
