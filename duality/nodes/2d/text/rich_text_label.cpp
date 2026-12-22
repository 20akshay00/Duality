#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/tree/idle_frames.h"

#include "duality/render/text/font.h"

DL_TYPE(RichTextLabel,
        DL_FIELD(width),
        DL_FIELD(lineSpacing),
        DL_FIELD(revealSpeed),
        DL_ACCESSOR(visibleCharacters, visibleCharacters, setVisibleCharacters),
        DL_SIGNAL(characterRevealed),
        DL_SIGNAL(revealEvent),
        DL_SIGNAL(revealFinished),
        DL_METHOD(skipReveal));

namespace {

constexpr uint32_t ONE_CHARACTER = 60 * 16; // progress_ per character: a second of frames, in 16ths of speed

} // namespace

label_text::TextBox RichTextLabel::textBox() const
{
    label_text::TextBox box = Label::textBox();
    box.lines = &lines_;
    box.wrapWidth = width;
    box.lineSpacing = lineSpacing;
    box.visibleCount = shown_;
    box.markupTint = drawnModulate();
    return box;
}

Vector2 RichTextLabel::textSize() const
{
    // Laid out apart from lines_, which the renderer lays out when it next draws the text.
    const label_text::TextBox box = textBox();
    const Font *f = box.font ? box.font : Font::find(Font::DEFAULT_NAME);
    if (!f)
        return {};
    text_lines::TextLines lines;
    text_lines::layOut(box.text, *f, width, align, lineSpacing, DL_MARKUP_COLORS, lines, name());
    if (lines.width == 0) // no ink: an empty text, or only spaces
        return {};
    const int height = lines.count * lines.lineHeight - lineSpacing;
    return Vector2{lines.width, height};
}

void RichTextLabel::textChanged()
{
    textGeneration_++;
    cursor_ = 0;
    waitFrames_ = 0;
    speedSixteenths_ = 16;
    progress_ = 0;
    revealing_ = true; // with no speed it finishes in the next frame, emitting its events
    shown_ = revealSpeed > 0 ? 0 : -1;
}

void RichTextLabel::setVisibleCharacters(int count)
{
    shown_ = count < 0 ? -1 : count;
    revealing_ = false;
}

void RichTextLabel::skipReveal()
{
    if (revealing_)
        finishReveal();
}

void RichTextLabel::finishReveal()
{
    revealing_ = false;
    shown_ = -1;
    revealFinished.emit();
}

// Reads the text from the cursor: the codes it reaches act (a wait stops the frame), and each
// character costs ONE_CHARACTER of progress.
void RichTextLabel::engineProcess()
{
    if (!revealing_)
        return;
    idle_frames::requestFrame(); // revealing, or waiting inside the text: counted in frames
    const bool instant = revealSpeed <= 0;
    if (waitFrames_ > 0 && !instant)
    {
        waitFrames_--;
        return;
    }
    if (!instant)
        progress_ += uint32_t(revealSpeed) * speedSixteenths_;
    const char *text = displayedText();
    const uint32_t generation = textGeneration_;
    while (revealing_)
    {
        const char *p = text + cursor_;
        if (*p == '\0')
        {
            finishReveal();
            return;
        }
        if (const int n = markup::codeLength(p))
        {
            cursor_ = uint16_t(cursor_ + n);
            if (*p == markup::WAIT && !instant)
            {
                waitFrames_ = uint8_t(p[1]); // from the next frame on
                progress_ = 0;                             // no burst of characters after it
                return;
            }
            if (*p == markup::SPEED)
                speedSixteenths_ = uint8_t(p[1]);
            else if (*p == markup::SPEED_END)
                speedSixteenths_ = 16;
            else if (*p == markup::EVENT)
            {
                int k = 0;
                for (const char *c = p + 1; *c && *c != markup::EVENT_END && k < markup::MAX_EVENT_NAME; c++)
                    eventName_[k++] = *c;
                eventName_[k] = '\0';
                revealEvent.emit(eventName_);
                if (generation != textGeneration_)
                    return; // a handler set new text
            }
            continue;
        }
        if (*p == '\n')
        {
            cursor_++;
            continue;
        }
        if (!instant)
        {
            if (progress_ < ONE_CHARACTER)
                return;
            progress_ -= ONE_CHARACTER;
            shown_++;
        }
        cursor_++;
        if (*p != ' ' && !instant)
        {
            characterRevealed.emit();
            if (generation != textGeneration_)
                return;
        }
    }
}
