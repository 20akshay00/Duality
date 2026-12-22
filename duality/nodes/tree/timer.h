// Timer: emits `timeout` after a wait, once or repeating (Godot's Timer). It counts whole frames:
// start() turns waitTime into frames, rounded to the nearest, at least one, so a 1-second timer
// fires on exactly the 60th frame. A tween (tweenInterval + tweenCallback) does the same from code;
// a Timer is set up in the scene file and can be stopped, paused and read.
//
//     { "name": "SpawnTimer", "type": "Timer", "props": { "waitTime": 2, "autostart": true } }
//     "connections": [ { "from": "SpawnTimer", "signal": "timeout", "to": ".", "method": "spawnEnemy" } ]

#pragma once

#include "duality/core/math/scalar/fixed.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/tree/idle_frames.h"

/// Emits `timeout` after `waitTime` seconds, then again every `waitTime` seconds unless `oneShot`.
///
/// Use it for things that happen on a clock: an enemy every two seconds, a bomb's fuse, a cooldown, a
/// countdown read on screen with `timeLeft()`. `autostart` starts it when it enters the tree; otherwise
/// the game calls `start()`:
///
///     fuse->start();                                     // waitTime seconds from now
///     fuse->timeout.connect<&Bomb::explode>(this);
///
/// It counts whole frames (60 a second): the wait is rounded to the nearest frame and is at least one
/// frame. It counts only while it is in the tree and not `paused`, and it keeps its count when it
/// leaves the tree. It costs no memory beyond the node.
class Timer : public Node
{
    DL_NODE(Timer, Node)

public:
    /// How long to wait, in seconds; rounded to whole frames (60 a second), at least one frame. A
    /// change takes effect at the next start or repeat.
    /// @range 0 3600 0.05
    fx12 waitTime = 1;
    /// Stop after the first `timeout` (true), or start over and repeat (false).
    bool oneShot = false;
    /// Start when the node enters the tree, unless it is running already.
    bool autostart = false;
    /// Hold the count where it is while true; `timeout` waits until it is false again.
    bool paused = false;
    /// Emitted when the wait is over.
    Signal<Timer &> timeout;

    /// Starts the wait from the beginning, `waitTime` seconds long (a running timer starts over).
    void start();
    /// Stops the timer; `timeout` isn't emitted.
    void stop();
    /// Whether it is stopped: before start(), after stop(), or after a one-shot timeout.
    bool isStopped() const { return framesLeft_ == 0; }
    /// The seconds left before `timeout`; 0 when stopped.
    fx12 timeLeft() const;

protected:
    void engineEnterTree() override;
    void engineProcess() override;

private:
    int framesLeft_ = 0; // 0: stopped
    CountedFrames counted_;
};
