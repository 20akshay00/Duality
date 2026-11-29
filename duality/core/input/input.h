// Input: buttons and stylus, sampled once per frame.
//
// All queries refer to the current frame, so every node that asks during one
// frame sees the same answer. The platform layer reports the raw state
// (RawInput); input::update() derives pressed/released and drag start from it.
// Games only use the query functions.
//
// Actions (Godot's input map): a name for a set of buttons, asked about like a
// button. Held while any of its buttons is down; pressed on the frame the first
// goes down, released on the frame the last goes up.
//
//     if (input::pressed("jump")) ...      // the name is hashed at compile time
//
// Built in: ui_accept (A, Start), ui_cancel (B), ui_up / ui_down / ui_left /
// ui_right (the d-pad); the GUI uses them (nodes/gui/control.h). A game adds or
// rebinds actions in an optional input.json beside its Makefile, compiled in by
// dlscene (duality.mk):
//
//     { "jump": ["A", "Up"], "ui_accept": ["A"] }
//
// and input::bind remaps one at run time (in RAM). Asking for an action nobody
// defined panics with its name. Touch isn't an action: it stays a position.
//
// The microphone is a button too: Mic is held while it hears more than the threshold (a firm
// blow, a shout), so an action can use it, and a player without one can press another button:
//
//     { "blow": ["Mic", "X"] }               // input.json
//     if (input::held("blow")) ...
//     fx12 strength = input::micLevel();      // how loud, 0-1, for "the harder, the faster"
//
// The microphone is powered only while a game uses it: an action that has Mic, or calls to
// micLevel() or the Mic button's queries in the last frame or two (and while audio:: records). PC host: the default
// recording device; holding M is a blow.

#pragma once

#include "duality/core/hash.h"
#include "duality/core/math/fixed.h"

#include <cstdint>
#include <initializer_list>

namespace input {

// Bit layout matches the DS keypad register, so the DS layer copies it as-is.
enum class Button : uint32_t
{
    A = 1u << 0, B = 1u << 1, Select = 1u << 2, Start = 1u << 3,
    Right = 1u << 4, Left = 1u << 5, Up = 1u << 6, Down = 1u << 7,
    R = 1u << 8, L = 1u << 9, X = 1u << 10, Y = 1u << 11,
    Mic = 1u << 16, // the microphone louder than the threshold (setMicThreshold); not a key
};

bool held(Button b);     // is down this frame
bool pressed(Button b);  // went down this frame (true for exactly one frame)
bool released(Button b); // went up this frame (true for exactly one frame)

// An action's name and its hash. The constructor is `consteval`: an Action is made
// from a string literal at compile time, so input::pressed("jump") searches a small
// table by number. A name only known at run time: Action::named(text).
struct Action
{
    const char *name;
    uint32_t id;

    consteval Action(const char *n) : name(n), id(core::hashName(n)) {}
    static constexpr Action named(const char *n) { return Action(n, core::hashName(n)); }

private:
    constexpr Action(const char *n, uint32_t i) : name(n), id(i) {}
};

bool held(Action a);
bool pressed(Action a);
bool released(Action a);

// Set an action's buttons (replacing them), adding the action if it's new. At most
// DL_INPUT_ACTIONS actions (default 32, built-in ones included); more panics.
void bind(Action a, std::initializer_list<Button> buttons);
void bind(Action a, uint32_t buttonBits); // Button bits OR'd together
uint32_t buttons(Action a);               // its Button bits; panics if there's no such action
bool hasAction(Action a);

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

// The microphone: how loud it is this frame, 0 (silence) to 1 (a firm blow; core/input/
// mic_level.h); 0 while muted. The Mic button is held from the frame the level reaches the
// threshold until it falls below three quarters of it (so it doesn't flicker at the edge).
fx12 micLevel();
void setMicThreshold(fx12 level); // default 0.5
fx12 micThreshold();

// The lid (not muted by transitions: it isn't a game input). The engine itself
// reacts to it: onPaused() / onResumed() on every node, and sleep (platform/os.h).
bool lidClosed();
bool lidJustClosed(); // closed this frame
bool lidJustOpened(); // opened this frame

// --- Engine-internal -----------------------------------------------------------

// What the platform reports each frame: the current state only, no edges.
struct RawInput
{
    uint32_t buttons = 0; // Button bits currently held
    bool touching = false;
    int touchX = 0, touchY = 0;
    bool lidClosed = false;
    int micLevel = 0; // fx12 raw, 0-4096 (core/input/mic_level.h); 0 while the microphone is off
};

void update(const RawInput &raw); // called once per frame by the app loop

// The generated input.cpp (dlscene, from the game's input.json) binds the game's
// actions with globals of this type, before main() runs.
struct ActionRegistration
{
    ActionRegistration(Action a, uint32_t buttonBits) { bind(a, buttonBits); }
};

void resetActions(); // back to the built-in actions alone (tests)

// Whether the game uses the microphone (the app powers it only then): an action has Mic, or
// micLevel() or the Mic button was asked about this frame or the last.
bool micWanted();

// While muted, every query answers "nothing": no button held, pressed or released,
// no touch (the position stays). The state is still tracked, so a key held through
// the mute isn't "pressed" again when it ends. A scene transition's "out" mutes.
void setMuted(bool muted);
bool muted();

} // namespace input
