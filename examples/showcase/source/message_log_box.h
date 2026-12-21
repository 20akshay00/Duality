// The message log box (scenes/message_log_box.scene.json): a MessageLog in a frame, copied into the
// game by the editor (Templates > Messages) and then the game's own to restyle. Three lines show,
// the newest at the bottom and the older ones dimmer; an arrow bobs while a line waits for A.
//
// Its parts are found by name: Log (the MessageLog, its Label children the lines) and More (the
// arrow). Add a line by adding a Label under Log, one 16-pixel row lower, and making the frame
// taller. A battle script posts through the log and waits for it:
//
//     NodeRef<MessageLog> log;   // "MessageLogBox/Log" in the scene that instances the box
//
//     log->post("BATTLE_START");
//     log->postFormat(tr("BATTLE_DAMAGE"), damage);
//     co_await log->idle;

#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/text/message_log.h"
#include "duality/nodes/tree/tween.h"

/// Three lines of posted messages in a frame, with an arrow while a line waits for the button.
class MessageLogBox : public Node2D
{
    DL_NODE(MessageLogBox, Node2D)

public:
    void ready() override
    {
        log_ = getNode<MessageLog>("Log");
        more_ = getNode<Sprite2D>("More");
        const Vector2 home = more_->position;
        Tween &bob = createTween().setLoops(); // forever; only seen while a line waits
        bob.tweenProperty(*more_, "position", home + Vector2{0, 2}, 12).setTrans(Trans::Sine);
        bob.tweenProperty(*more_, "position", home, 12).setTrans(Trans::Sine);
    }

    void process() override
    {
        more_->visible = log_->isWaiting();
    }

private:
    MessageLog *log_ = nullptr;
    Sprite2D *more_ = nullptr;
};
