// LockstepLoop: what the frame loop (app.cpp) asks of a game several consoles play over local wireless.
// local_play.h implements it, and says when each call comes.
//
// The calls are virtual so that the loop names no code of local_play.cpp: a DS game with no LocalSession
// in a scene is linked without any of it (duality.mk, LOCAL_PLAY_LIB). app.cpp must call nothing else in this folder.

#pragma once

#include "duality/core/input/player_input.h"

#include <cstdint>

class Node;

class LockstepLoop
{
public:
    // The console's session while it is in use, or nullptr.
    static LockstepLoop *active() { return active_; }

    virtual void receive() = 0;
    virtual bool waiting() const = 0; // another console's input for this frame is missing
    virtual bool playing() const = 0;
    virtual void beginFrame(const input::PlayerInput &own) = 0;
    // After the frame ran, with both screens' roots (null where there is no scene).
    virtual void endFrame(const Node *mainRoot, const Node *subRoot) = 0;
    virtual void send() = 0;

    virtual const char *sceneToLoad() const = 0; // the scene the host started, or nullptr
    virtual void beginLoading() = 0;
    virtual void sceneLoaded() = 0;

    // The frame on which the consoles' games differed, once every console knows, or lockstep::NO_FRAME.
    virtual uint32_t outOfStepFrame() const = 0;
    virtual int outOfStepPlayer() const = 0;

protected:
    ~LockstepLoop() = default; // never deleted through this
    inline static LockstepLoop *active_ = nullptr;
};
