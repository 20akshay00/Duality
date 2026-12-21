// MessageLog (docs/game-features-plan.md, F16): lines shown one at a time on Label children,
// scrolling up; Wait mode moves on with a button press (never the press of the frame a line
// appeared), Auto mode after lineSeconds; `idle` once the queue is empty; a full queue panics.

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/message_log.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <cstring>

namespace {

struct Listener : Node
{
    int idles = 0;
    int waits = 0;
    int shown = 0;
    void onIdle() { idles++; }
    void onWaiting() { waits++; }
    void onLineShown(const char *) { shown++; }
};

// A log with two lines, in a tree, input cleared.
struct Battle
{
    Node2D root;
    MessageLog log;
    Label top, bottom;
    Listener listener;
    SceneTree tree;

    Battle()
    {
        input::resetActions();
        input::update({});
        log.addChild(top);
        log.addChild(bottom);
        root.addChild(log);
        log.idle.connect<&Listener::onIdle>(&listener);
        log.waiting.connect<&Listener::onWaiting>(&listener);
        log.lineShown.connect<&Listener::onLineShown>(&listener);
        tree.setRoot(root);
    }

    // One frame, with A held or not (`ui_accept` is A or Start).
    void frame(bool a = false)
    {
        input::RawInput raw;
        raw.buttons = a ? uint32_t(input::Button::A) : 0;
        input::update(raw);
        tree.process();
    }
    void tap()
    {
        frame(true);
        frame(false);
    }
    bool shows(const char *t, const char *b) const
    {
        return std::strcmp(top.text(), t) == 0 && std::strcmp(bottom.text(), b) == 0;
    }
};

} // namespace

TEST(message_log_waits_for_the_button_line_by_line_and_scrolls_up)
{
    Battle b;
    b.log.post("The hero attacks!");
    b.log.post("Hit!");
    b.log.post("The slime melts.");
    CHECK(b.shows("", "The hero attacks!")); // the first line shows at once
    CHECK(b.log.isWaiting() && b.log.pendingLines() == 2 && b.listener.waits == 1);

    b.frame();
    b.frame();
    CHECK(b.shows("", "The hero attacks!")); // no press, no move

    b.tap();
    CHECK(b.shows("The hero attacks!", "Hit!"));
    b.tap();
    CHECK(b.shows("Hit!", "The slime melts."));
    CHECK(b.listener.idles == 0 && !b.log.isIdle());
    b.tap();
    CHECK(b.listener.idles == 1 && b.log.isIdle());
    CHECK(b.shows("Hit!", "The slime melts.")); // done lines stay shown
    CHECK(b.listener.shown == 3 && b.listener.waits == 3);
}

TEST(message_log_ignores_the_press_of_the_frame_a_line_appeared)
{
    Battle b;
    b.log.post("One");
    b.frame(true); // held through the frame "One" appeared: not counted
    b.frame(true);
    CHECK(b.shows("", "One") && b.log.isWaiting());
    b.frame(false);
    b.frame(true); // a new press
    CHECK(b.log.isIdle());

    // A line posted on the frame its press is seen (the game answers the press) waits for another.
    b.frame(false);
    input::RawInput raw;
    raw.buttons = uint32_t(input::Button::A);
    input::update(raw);
    b.log.post("Two");
    b.tree.process();
    b.frame(true);
    CHECK(b.log.isWaiting());
}

TEST(message_log_auto_mode_holds_each_line_for_line_seconds)
{
    Battle b;
    b.log.advance = MessageAdvance::Auto;
    b.log.lineSeconds = 0.5_fx; // 30 frames
    b.log.post("A");
    b.log.post("B");
    CHECK(b.listener.waits == 0);
    for (int i = 0; i < 30; i++)
        b.frame();
    CHECK(b.shows("", "A")); // the frame it appeared isn't counted
    b.frame();
    CHECK(b.shows("A", "B"));
    for (int i = 0; i < 30; i++)
        b.frame();
    CHECK(b.listener.idles == 0);
    b.frame();
    CHECK(b.listener.idles == 1 && b.log.isIdle());
}

TEST(message_log_keeps_keys_formats_text_and_clears)
{
    Battle b;
    b.log.advance = MessageAdvance::Auto;
    b.log.post("BATTLE_100%"); // as is: '%' is just a character, a key stays a key
    CHECK(std::strcmp(b.bottom.text(), "BATTLE_100%") == 0);
    b.log.postFormat("The %s takes %d damage.", "slime", 12);
    b.log.clear();
    CHECK(b.shows("", "") && b.log.isIdle() && b.log.pendingLines() == 0);
    b.log.postFormat("The %s takes %d damage.", "slime", 12);
    CHECK(b.shows("", "The slime takes 12 damage."));
    CHECK(b.listener.idles == 0);
}

TEST(message_log_panics_when_its_queue_is_full_or_it_has_no_labels)
{
    Battle b;
    for (int i = 0; i <= MessageLog::QUEUE_SIZE; i++) // one shows, QUEUE_SIZE wait
        b.log.post("line");
    CHECK_PANICS(b.log.post("one too many"));

    Node2D root;
    MessageLog empty;
    root.addChild(empty);
    SceneTree tree;
    CHECK_PANICS(tree.setRoot(root));
}
