// Input: buttons and stylus, sampled once per frame.
//
// All queries refer to the current frame, so every node that asks during one
// frame sees the same answer. The platform layer reports the raw state
// (RawInput); input::update() derives pressed/released and drag start from it.
// Games only use the query functions.

#pragma once

#include <cstdint>

namespace input {

// Bit layout matches the DS keypad register, so the DS layer copies it as-is.
enum class Button : uint32_t
{
    A = 1u << 0, B = 1u << 1, Select = 1u << 2, Start = 1u << 3,
    Right = 1u << 4, Left = 1u << 5, Up = 1u << 6, Down = 1u << 7,
    R = 1u << 8, L = 1u << 9, X = 1u << 10, Y = 1u << 11,
};

bool held(Button b);     // is down this frame
bool pressed(Button b);  // went down this frame (true for exactly one frame)
bool released(Button b); // went up this frame (true for exactly one frame)

// Stylus. Coordinates are bottom-screen pixels: x in [0, 256), y in [0, 192).
struct Touch
{
    bool held = false;     // stylus is on the screen
    bool pressed = false;  // touched down this frame
    bool released = false; // lifted this frame

    int x = 0, y = 0;           // current position; keeps the last value after release
    int startX = 0, startY = 0; // where the current (or last) touch began

    int dragX() const { return x - startX; }
    int dragY() const { return y - startY; }
};

const Touch &touch();

// --- Engine-internal -----------------------------------------------------------

// What the platform reports each frame: the current state only, no edges.
struct RawInput
{
    uint32_t buttons = 0; // Button bits currently held
    bool touching = false;
    int touchX = 0, touchY = 0;
};

void update(const RawInput &raw); // called once per frame by the app loop

// While muted, every query answers "nothing": no button held, pressed or released,
// no touch (the position stays). The state is still tracked, so a key held through
// the mute isn't "pressed" again when it ends. A scene transition's "out" mutes.
void setMuted(bool muted);
bool muted();

} // namespace input
