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
#include "duality/core/input/gestures.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/scalar/fixed.h"

#include <cstdint>
#include <initializer_list>

/// @page Input
/// Buttons, actions, the stylus, the microphone and the lid, read once per frame.
///
/// Every query answers for the current frame, so all nodes see the same answer during it.
/// Games ask about actions, names for a set of buttons:
///
///     if (input::pressed("jump")) ...          // went down this frame
///     if (input::held(input::Button::Left)) ... // a button itself
///     const input::Touch &t = input::touch();    // the stylus, in bottom-screen pixels
///
/// Built-in actions: ui_accept (A, Start), ui_cancel (B), ui_up, ui_down, ui_left, ui_right
/// (the d-pad); the GUI uses them. A game adds or rebinds actions in `input.json` beside its
/// Makefile, `{ "jump": ["A", "Up"], "ui_accept": ["A"] }`, and input::bind changes one while
/// the game runs. Asking about an action nobody defined panics with its name.
///
/// The stylus's gestures (tap, double tap, long press, drag, flick) are worked out once a frame:
/// `input::gestures()`. A GUI control receives them through its `guiInput` signal.
///
/// The microphone is a button too: `Mic` is held while it hears more than the threshold (a firm
/// blow, a shout), so an action can list it beside a button for players without one
/// (`"blow": ["Mic", "X"]`); micLevel() says how loud. It is powered only while the game asks
/// about it. PC host: the default recording device; holding M is a blow.
///
/// In a game several consoles play together (a LocalSession), a script asks for one player's input,
/// `input::player(n).held("jump")`; the functions here stay this console's own.
///
/// During a scene transition's "out" half, the old scene's input is muted: nothing is held,
/// pressed or released.

namespace input {

// Bit layout matches the DS keypad register, so the DS layer copies it as-is.
/// A button of the console, or Mic.
enum class Button : uint32_t
{
    A = 1u << 0, B = 1u << 1, Select = 1u << 2, Start = 1u << 3,
    Right = 1u << 4, Left = 1u << 5, Up = 1u << 6, Down = 1u << 7,
    R = 1u << 8, L = 1u << 9, X = 1u << 10, Y = 1u << 11,
    /// The microphone louder than micThreshold() (setMicThreshold): held like a key.
    Mic = 1u << 16,
};

/// True while the button is down.
bool held(Button b);
/// True on the frame the button went down (for exactly one frame).
bool pressed(Button b);
/// True on the frame the button went up (for exactly one frame).
bool released(Button b);

// The constructor is `consteval`: an Action is made from a string literal at compile time,
// so input::pressed("jump") searches a small table by number.
/// An action, by its name: written as a string literal, `input::pressed("jump")`.
///
/// A name known only while the game runs (built from text): `input::Action::named(text)`.
struct Action
{
    const char *name;
    uint32_t id;

    consteval Action(const char *n) : name(n), id(core::hashName(n)) {}
    /// The action named `n`, a string made while the game runs.
    static constexpr Action named(const char *n) { return Action(n, core::hashName(n)); }

private:
    constexpr Action(const char *n, uint32_t i) : name(n), id(i) {}
};

/// True while any of the action's buttons is down.
bool held(Action a);
/// True on the frame the first of the action's buttons went down.
bool pressed(Action a);
/// True on the frame the last of the action's buttons went up.
bool released(Action a);

/// How strongly the action is held, 0 to 1. The DS's buttons are on or off, so a button gives
/// 1 while down; an action with Mic gives the microphone's level (micLevel()) while no button is
/// down, so a blow can be gentle or firm.
fx12 strength(Action a);
/// One axis from two actions: strength(positive) - strength(negative), -1 to 1.
///
///     velocity.x = input::axis("left", "right") * runSpeed;
fx12 axis(Action negative, Action positive);
/// A direction from four actions: (axis(negativeX, positiveX), axis(negativeY, positiveY)),
/// shortened to length 1 when longer, so diagonals are no faster. y grows downward.
///
///     velocity = input::vector("left", "right", "up", "down") * speed;
Vector2 vector(Action negativeX, Action positiveX, Action negativeY, Action positiveY);

/// Sets an action's buttons, replacing its old ones, and adds the action if it is new.
///
///     input::bind("jump", {input::Button::B, input::Button::Up});
///
/// The change lasts until the game is switched off. At most 32 actions, built-in ones
/// included (raise it in Project Settings > Engine limits); more panics.
void bind(Action a, std::initializer_list<Button> buttons);
/// Sets an action's buttons from Button bits OR'd together, as bind(a, {...}) does.
void bind(Action a, uint32_t buttonBits);
/// The action's buttons, as Button bits OR'd together. Panics if there is no such action.
uint32_t buttons(Action a);
/// True if the action exists (built in, in input.json, or bound).
bool hasAction(Action a);

/// The stylus on the bottom screen. Positions are in pixels: x in [0, 256), y in [0, 192).
struct Touch
{
    /// True while the stylus is on the screen.
    bool held = false;
    /// True on the frame the stylus touched down.
    bool pressed = false;
    /// True on the frame the stylus was lifted.
    bool released = false;

    /// The current position; keeps the last value after the stylus is lifted.
    int x = 0, y = 0;
    /// Where the current (or last) touch began.
    int startX = 0, startY = 0;

    /// How far the stylus has moved right since the touch began, in pixels.
    int dragX() const { return x - startX; }
    /// How far the stylus has moved down since the touch began, in pixels.
    int dragY() const { return y - startY; }

    // The next frame's stylus: works out pressed, released and where the touch began.
    void moveTo(bool touching, int toX, int toY);
};

/// The stylus this frame.
const Touch &touch();

/// What the stylus did this frame: tap, double tap, long press, drag, flick. Nothing while input is
/// muted; a touch in progress when the mute began is forgotten.
const Gestures &gestures();
/// Changes the gesture thresholds (dead zone, tap and long-press times, flick speed) until the game
/// is switched off. The project's defaults come from input.json's `"gestures"` object.
void setGestureSettings(const GestureSettings &settings);
/// The gesture thresholds in use.
const GestureSettings &gestureSettings();

/// How loud the microphone is this frame: 0 (silence) to 1 (a firm blow); 0 while input is muted.
///
/// The Mic button is held from the frame the level reaches micThreshold() until it falls below
/// three quarters of it, so it doesn't flicker at the edge.
fx12 micLevel();
/// Sets the level, 0 to 1, at which the Mic button is held. Default: 0.5.
void setMicThreshold(fx12 level);
/// The level, 0 to 1, at which the Mic button is held.
fx12 micThreshold();

// The engine itself reacts to the lid: onLidClosed() / onLidOpened() on every node, and sleep
// (platform/os.h).
/// True while the lid is closed. Not muted by transitions.
///
/// On the frame the lid closes every node's onLidClosed() runs, and then the console sleeps
/// until it opens (unless `os::setSleepOnLid(false)`). PC host: F3 is the lid.
bool lidClosed();
/// True on the frame the lid closed.
bool lidJustClosed();
/// True on the frame the lid opened.
bool lidJustOpened();

// The engine reacts to the DSi's power button too: onPowerButton() on every node, then the reset.
/// True on the frame the DSi's power button was pressed (a DSi build: `CONSOLE := DSi` or
/// `DSI_SYSTEM := 1`). Every node's onPowerButton() runs that frame; after it the console goes back
/// to the menu it was started from, or turns off if the button was held. PC host: F8 (then it quits).
bool powerButtonJustPressed();

// --- Engine-internal -----------------------------------------------------------

// What the platform reports each frame: the current state only, no edges.
struct RawInput
{
    uint32_t buttons = 0; // Button bits currently held
    bool touching = false;
    int touchX = 0, touchY = 0;
    bool lidClosed = false;
    bool powerPressed = false; // the power button was pressed: true from then on, until the reset
    int micLevel = 0; // fx12 raw, 0-4096 (core/input/mic_level.h); 0 while the microphone is off
};

void update(const RawInput &raw); // called once per frame by the app loop

// What a pausable node reads (nodes/tree/pausing.h). It doesn't run on every frame, and the edges above
// last one frame, so a press on a frame it was held would be lost to it. This keeps a second state for
// such nodes, one step per frame they run: a press while they were Held is kept for that frame; one while
// they were Paused belonged to the menu and is dropped, though a button let go then is still released().
enum class PausableNodes : uint8_t { Run, Held, Paused };
void updateHeldOver(PausableNodes nodes); // once per update(), after it
bool hasHeldOver();                       // the two states may differ now
void useHeldOver(bool on);                // every reading function answers from the second state
bool usingHeldOver();
void resetHeldOver();

// The generated input.cpp (dlscene, from the game's input.json) binds the game's
// actions with globals of this type, before main() runs.
struct ActionRegistration
{
    ActionRegistration(Action a, uint32_t buttonBits) { bind(a, buttonBits); }
};

// The generated input.cpp sets the project's gesture thresholds (input.json's "gestures") with a
// global of this type.
struct GestureSettingsRegistration
{
    GestureSettingsRegistration(const GestureSettings &s) { setGestureSettings(s); }
};

// An action's place in the action table, the same in every console's copy of a game. Panics if there is
// no such action.
int actionIndex(Action a);
// The actions held now, bit i for the table's i-th; muted or not. Panics past 32 actions.
uint32_t heldActions();
// Of the actions' names in the table's order: equal when two consoles' heldActions() bits mean the same.
uint32_t actionTableHash();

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
