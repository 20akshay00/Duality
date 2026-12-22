// MessageLog: lines posted one after another ("The slime takes 12 damage."), shown on its Label
// children top to bottom, each waiting for a button or held for a time (docs/game-features-plan.md,
// F16; site/internals/text-and-dialogue.md, "The message log").
//
//     { "name": "Log", "type": "MessageLog", "props": { "advance": "Wait", "nextAction": "battle_next" },
//       "children": [ { "name": "Line1", "type": "Label", "props": { "position": [0, 0] } },
//                     { "name": "Line2", "type": "Label", "props": { "position": [0, 14] } } ] }
//
//     log->post("BATTLE_START");                              // a key: its Label translates it
//     log->postFormat(tr("BATTLE_DAMAGE"), "slime", 12);     // formatted now, as Label::format
//     co_await log->idle;                                     // every line shown and done with
//
// Posted lines wait in a fixed queue inside the node (QUEUE_SIZE lines, each a Label's length): no
// heap, and a full queue stops the game with a message naming the log. A shown line is the Label's own
// text, so scrolling copies text from one Label to the one above it.

#pragma once

#include "duality/core/math/scalar/fixed.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/signal.h"

#include <cstdint>

/// How a message log moves from one line to the next.
enum class MessageAdvance : uint8_t
{
    /// Each line waits for the `nextAction` button before the next one shows.
    Wait,
    /// Each line stays `lineSeconds`, then the next one shows.
    Auto,
};

DL_ENUM(MessageAdvance,
        DL_ENUM_VALUE(MessageAdvance, Wait),
        DL_ENUM_VALUE(MessageAdvance, Auto))

/// Lines of text posted one after another, shown on its Label children: a battle's or a log's messages.
///
/// Give it one Label child per line it shows, top to bottom; their position, font and colour are the
/// lines' look. A posted line appears on the last Label and the older lines move up one; the top one
/// leaves. Lines posted while one is showing wait their turn: in `Wait` mode each line waits for the
/// `nextAction` button, in `Auto` mode it stays `lineSeconds`. When the last line is done, `idle` is
/// emitted, so a battle written as a coroutine posts its lines and waits:
///
///     log->post("The hero attacks!");
///     log->postFormat(tr("BATTLE_DAMAGE"), 12);   // "The slime takes %d damage."
///     co_await log->idle;
///
/// A line is one Label's text: at most 47 characters (Engine limits), cut beyond that. A posted key of the
/// game's strings.csv stays a key, so its Label shows it in the current language; postFormat's text is
/// fixed when it is posted. At most 16 lines wait at once; one more stops the game with a message.
class MessageLog : public Node2D
{
    DL_NODE(MessageLog, Node2D)

public:
    static constexpr int QUEUE_SIZE = 16;

    /// Wait: each line waits for the `nextAction` button. Auto: each line stays `lineSeconds`.
    MessageAdvance advance = MessageAdvance::Wait;
    /// The input action that moves a waiting line on (input.json, or a built-in one such as `ui_accept`).
    /// @showIf advance Wait
    const char *nextAction = "ui_accept";
    /// How long each line stays in Auto mode, in seconds; rounded to whole frames (60 a second), at
    /// least one frame.
    /// @range 0 60 0.05
    /// @showIf advance Auto
    fx12 lineSeconds = 1;

    /// Emitted when a line appears, with its text (a key as posted): a sound or an animation per line.
    Signal<const char *> lineShown;
    /// Emitted in Wait mode when a line starts waiting for `nextAction`: show a prompt (`isWaiting()` says
    /// when to hide it).
    Signal<> waiting;
    /// Emitted when the last line is done with (Wait: its button pressed; Auto: its time over) and no
    /// line waits. Wait for it right after posting: `co_await log->idle`.
    Signal<> idle;

    /// Adds a line as is ('%' is just a character); a key of the game's strings.csv shows translated.
    /// Shows at once if the log is idle, else after the lines before it.
    void post(const char *text);
    /// Adds a line made printf-style: `log->postFormat(tr("BATTLE_DAMAGE"), damage)`. The text is fixed
    /// when posted (a language change doesn't redo it) and cut at 47 characters.
    void postFormat(const char *format, ...) __attribute__((format(printf, 2, 3)));
    /// Empties the Labels and drops the waiting lines; `idle` isn't emitted.
    void clear();

    /// True when no line is showing that waits or is held, and none is queued.
    bool isIdle() const { return !busy_; }
    /// True while a line waits for `nextAction` (Wait mode).
    bool isWaiting() const { return busy_ && advance == MessageAdvance::Wait; }
    /// How many posted lines haven't been shown yet.
    int pendingLines() const { return count_; }

protected:
    void engineEnterTree() override;
    void engineProcess() override;

private:
    char queue_[QUEUE_SIZE][Label::MAX_LENGTH + 1] = {};
    int head_ = 0;  // the oldest queued line
    int count_ = 0; // lines in the queue
    bool busy_ = false;    // a shown line still waits or is held
    bool armed_ = false;   // its button may move it on: not on the frame it appeared
    int framesLeft_ = 0;   // Auto: frames the shown line still stays

    char *enqueue();
    void showNext();
    void finishLine();
};
