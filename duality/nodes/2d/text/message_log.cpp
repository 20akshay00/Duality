#include "duality/nodes/2d/text/message_log.h"
#include "duality/nodes/tree/idle_frames.h"

#include "duality/core/assert.h"
#include "duality/core/input/input.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

DL_TYPE(MessageLog,
        DL_FIELD(advance),
        DL_FIELD(nextAction),
        DL_FIELD(lineSeconds),
        DL_SIGNAL(lineShown),
        DL_SIGNAL(waiting),
        DL_SIGNAL(idle),
        DL_METHOD(post),
        DL_METHOD(clear));

namespace {

constexpr int FRAMES_PER_SECOND = 60;
constexpr fx12 LONGEST = 3600; // seconds: lineSeconds * 60 stays inside fx12's range, as Timer

int framesFor(fx12 seconds)
{
    if (seconds > LONGEST)
        seconds = LONGEST;
    const int frames = (seconds * FRAMES_PER_SECOND).roundToInt();
    return frames < 1 ? 1 : frames;
}

} // namespace

char *MessageLog::enqueue()
{
    DL_ASSERT(count_ < QUEUE_SIZE, "MessageLog '%s': more than %d lines posted and not yet shown; wait for "
              "`idle` before posting more", name(), QUEUE_SIZE);
    char *slot = queue_[(head_ + count_) % QUEUE_SIZE];
    count_++;
    return slot;
}

void MessageLog::post(const char *text)
{
    char *slot = enqueue();
    std::snprintf(slot, Label::MAX_LENGTH + 1, "%s", text);
    if (!busy_)
        showNext();
}

void MessageLog::postFormat(const char *format, ...)
{
    char *slot = enqueue();
    va_list args;
    va_start(args, format);
    std::vsnprintf(slot, Label::MAX_LENGTH + 1, format, args);
    va_end(args);
    if (!busy_)
        showNext();
}

void MessageLog::clear()
{
    for (Node &child : children())
        if (Label *line = child.as<Label>())
            line->setText("");
    head_ = 0;
    count_ = 0;
    busy_ = false;
}

// Moves every line up one Label and puts the oldest queued line on the last.
void MessageLog::showNext()
{
    const char *text = queue_[head_];
    Label *above = nullptr;
    for (Node &child : children())
    {
        Label *line = child.as<Label>();
        if (!line)
            continue;
        if (above)
            above->setText(line->text());
        above = line;
    }
    DL_ASSERT(above, "MessageLog '%s' has no Label children to show its lines on", name());
    above->setText(text);
    head_ = (head_ + 1) % QUEUE_SIZE;
    count_--;

    busy_ = true;
    armed_ = false;
    framesLeft_ = framesFor(lineSeconds);
    lineShown.emit(above->text());
    if (busy_ && advance == MessageAdvance::Wait) // a lineShown handler may have cleared the log
        waiting.emit();
}

void MessageLog::finishLine()
{
    if (count_ > 0)
    {
        showNext();
        return;
    }
    busy_ = false;
    idle.emit(); // last: a handler may post again
}

void MessageLog::engineEnterTree()
{
    bool hasLine = false;
    for (Node &child : children())
        hasLine = hasLine || child.is<Label>();
    DL_ASSERT(hasLine, "MessageLog '%s' needs Label children, one per line it shows", name());
}

void MessageLog::engineProcess()
{
    if (!busy_)
        return;
    if (!armed_ || advance != MessageAdvance::Wait)
        idle_frames::requestFrame(); // counting down (a Wait line waits for a press, which wakes the loop)
    // A line shown this frame, before or after this pass, starts counting next frame: the press that
    // moved the previous line on (or that the game answered by posting) must not skip the new one, and
    // an Auto line stays its whole time wherever in the frame it was posted.
    if (!armed_)
    {
        armed_ = true;
        return;
    }
    if (advance == MessageAdvance::Wait)
    {
        if (input::pressed(input::Action::named(nextAction)))
            finishLine();
    }
    else if (--framesLeft_ <= 0)
        finishLine();
}
