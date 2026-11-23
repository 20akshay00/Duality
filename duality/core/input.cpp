#include "duality/core/input.h"

namespace input {

// Anonymous namespace: these are visible only inside this file.
namespace {
uint32_t held_ = 0, pressed_ = 0, released_ = 0;
Touch touch_;
} // namespace

bool held(Button b)     { return held_ & uint32_t(b); }
bool pressed(Button b)  { return pressed_ & uint32_t(b); }
bool released(Button b) { return released_ & uint32_t(b); }

const Touch &touch() { return touch_; }

void update(const RawInput &raw)
{
    // Edges by comparing with last frame: pressed = now and not before, etc.
    pressed_ = raw.buttons & ~held_;
    released_ = held_ & ~raw.buttons;
    held_ = raw.buttons;

    bool wasTouching = touch_.held;
    touch_.held = raw.touching;
    touch_.pressed = raw.touching && !wasTouching;
    touch_.released = !raw.touching && wasTouching;

    if (raw.touching)
    {
        touch_.x = raw.touchX;
        touch_.y = raw.touchY;
        if (touch_.pressed)
        {
            touch_.startX = touch_.x;
            touch_.startY = touch_.y;
        }
    }
}

} // namespace input
