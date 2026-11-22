// Input: buttons and stylus, sampled once per frame by the engine loop.
//
// All queries refer to the current frame, so every node that asks during one
// update() sees the same answer. Games never call poll(); app::run does.

#pragma once

#include <nds.h>

#include <cstdint>

namespace input {

enum class Button : uint32_t
{
    A = KEY_A, B = KEY_B, X = KEY_X, Y = KEY_Y,
    L = KEY_L, R = KEY_R,
    Start = KEY_START, Select = KEY_SELECT,
    Up = KEY_UP, Down = KEY_DOWN, Left = KEY_LEFT, Right = KEY_RIGHT,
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

void poll(); // engine-internal: sample hardware state for this frame

} // namespace input
