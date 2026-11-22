#include "engine/input.h"

namespace input {

// Anonymous namespace: these are visible only inside this file.
namespace {
uint32_t held_ = 0, down_ = 0, up_ = 0;
Touch touch_;
} // namespace

bool held(Button b)     { return held_ & uint32_t(b); }
bool pressed(Button b)  { return down_ & uint32_t(b); }
bool released(Button b) { return up_ & uint32_t(b); }

const Touch &touch() { return touch_; }

void poll()
{
    // scanKeys() compares against last frame's state; that's what makes
    // keysDown()/keysUp() "edges" rather than levels.
    scanKeys();
    held_ = keysHeld();
    down_ = keysDown();
    up_ = keysUp();

    touch_.held = held_ & KEY_TOUCH;
    touch_.pressed = down_ & KEY_TOUCH;
    touch_.released = up_ & KEY_TOUCH;

    if (touch_.held)
    {
        touchPosition t;
        touchRead(&t);
        touch_.x = t.px;
        touch_.y = t.py;
        if (touch_.pressed)
        {
            touch_.startX = touch_.x;
            touch_.startY = touch_.y;
        }
    }
}

} // namespace input
