#include "duality/core/input/input.h"

#include "duality/core/assert.h"
#include "duality/core/input/gesture_recognizer.h"
#include "duality/core/input/held_over.h"
#include "duality/core/input/player_input.h"
#include "duality/core/memory/engine_limits.h" // DL_INPUT_ACTIONS

namespace input {

// Anonymous namespace: these are visible only inside this file.
namespace {
uint32_t held_ = 0;
uint32_t heldBefore_ = 0; // last frame's held_: the edges are what differs
Touch touch_;

// The pausable nodes' state (updateHeldOver).
HeldOver heldOver_;
bool heldOverDiffers_ = false; // from the console's own
bool playersDiffer_ = false;   // a player's two states (player_input.h) differ
bool useHeldOver_ = false;

uint32_t heldNow() { return useHeldOver_ ? heldOver_.held : held_; }
uint32_t heldLast() { return useHeldOver_ ? heldOver_.heldBefore : heldBefore_; }
Touch mutedTouch_; // what touch() returns while muted: touch_ without its flags
bool muted_ = false;
bool lid_ = false, lidBefore_ = false;
bool power_ = false, powerBefore_ = false;
fx12 micLevel_ = 0;
fx12 micThreshold_ = fx12::fromRaw(2048);
bool micAsked_ = false, micAskedBefore_ = false; // micLevel() or the Mic button asked about, this frame and the last
// constinit: the generated input.cpp's GestureSettingsRegistration (a global's constructor, in any
// order across files) must find it ready.
constinit GestureRecognizer gestures_;
constinit GestureRecognizer heldOverGestures_; // fed the pausable nodes' touch
const Gestures NO_GESTURES{};

struct ActionEntry
{
    uint32_t id;
    const char *name;
    uint32_t buttons;
};

constexpr uint32_t bitsOf(std::initializer_list<Button> buttons)
{
    uint32_t b = 0;
    for (Button x : buttons)
        b |= uint32_t(x);
    return b;
}

constexpr ActionEntry entry(const char *name, std::initializer_list<Button> buttons)
{
    return {core::hashName(name), name, bitsOf(buttons)};
}

constexpr ActionEntry BUILTIN[] = {
    entry("ui_accept", {Button::A, Button::Start}),
    entry("ui_cancel", {Button::B}),
    entry("ui_up", {Button::Up}),
    entry("ui_down", {Button::Down}),
    entry("ui_left", {Button::Left}),
    entry("ui_right", {Button::Right}),
};
constexpr int BUILTIN_COUNT = int(sizeof BUILTIN / sizeof BUILTIN[0]);
static_assert(BUILTIN_COUNT <= DL_INPUT_ACTIONS);

// The table starts as the built-in actions. Its initialiser is a constant, so it
// is filled before any constructor runs: the generated input.cpp's registrations
// (constructors of globals, run in no particular order across files) find it ready.
struct ActionTable
{
    ActionEntry entries[DL_INPUT_ACTIONS];
    int count;
};

constexpr ActionTable builtinTable()
{
    ActionTable t{};
    for (int i = 0; i < BUILTIN_COUNT; i++)
        t.entries[i] = BUILTIN[i];
    t.count = BUILTIN_COUNT;
    return t;
}

constinit ActionTable actions_ = builtinTable();

ActionEntry *findAction(uint32_t id)
{
    for (int i = 0; i < actions_.count; i++)
        if (actions_.entries[i].id == id)
            return &actions_.entries[i];
    return nullptr;
}

uint32_t actionBits(Action a)
{
    const ActionEntry *e = findAction(a.id);
    DL_ASSERT(e, "input: there is no action '%s' (built in: ui_accept, ui_cancel, ui_up/down/left/right; "
                 "a game's own: input.json or input::bind)", a.name);
    return e->buttons;
}
} // namespace

// (Asking about the Mic button is using the microphone: micWanted.)
static uint32_t asked(Button b)
{
    if (b == Button::Mic)
        micAsked_ = true;
    return uint32_t(b);
}

bool held(Button b)     { return !muted_ && (heldNow() & asked(b)); }
bool pressed(Button b)  { return !muted_ && (heldNow() & ~heldLast() & asked(b)); }
bool released(Button b) { return !muted_ && (~heldNow() & heldLast() & asked(b)); }

bool held(Action a) { return !muted_ && (heldNow() & actionBits(a)); }

bool pressed(Action a)
{
    uint32_t b = actionBits(a);
    return !muted_ && (heldNow() & b) && !(heldLast() & b);
}

bool released(Action a)
{
    uint32_t b = actionBits(a);
    return !muted_ && !(heldNow() & b) && (heldLast() & b);
}

fx12 strength(Action a)
{
    const uint32_t b = actionBits(a);
    if (!muted_ && (heldNow() & b & ~uint32_t(Button::Mic)))
        return fx12(1);
    return (b & uint32_t(Button::Mic)) ? micLevel() : fx12(0); // micLevel() is 0 while muted
}

fx12 axis(Action negative, Action positive) { return strength(positive) - strength(negative); }

Vector2 vector(Action negativeX, Action positiveX, Action negativeY, Action positiveY)
{
    const Vector2 v{axis(negativeX, positiveX), axis(negativeY, positiveY)};
    return v.lengthSquared() > fx12(1) ? v.normalized() : v;
}

void bind(Action a, std::initializer_list<Button> buttons) { bind(a, bitsOf(buttons)); }

void bind(Action a, uint32_t buttonBits)
{
    if (ActionEntry *e = findAction(a.id))
    {
        e->buttons = buttonBits;
        return;
    }
    DL_ASSERT(actions_.count < DL_INPUT_ACTIONS, "input: more than %d actions, at '%s' (Project Settings > Engine limits > Input actions)",
              DL_INPUT_ACTIONS, a.name);
    actions_.entries[actions_.count++] = {a.id, a.name, buttonBits};
}

uint32_t buttons(Action a) { return actionBits(a); }
bool hasAction(Action a) { return findAction(a.id) != nullptr; }

int actionIndex(Action a)
{
    actionBits(a); // panics if there is none
    return int(findAction(a.id) - actions_.entries);
}

uint32_t heldActions()
{
    DL_ASSERT(actions_.count <= 32, "input: %d actions; a game consoles play together can share 32", actions_.count);
    uint32_t bits = 0;
    for (int i = 0; i < actions_.count; i++)
        if (held_ & actions_.entries[i].buttons)
            bits |= 1u << i;
    return bits;
}

uint32_t actionTableHash()
{
    uint32_t hash = 2166136261u; // FNV-1a's step, a word at a time
    for (int i = 0; i < actions_.count; i++)
        hash = (hash ^ actions_.entries[i].id) * 16777619u;
    return hash;
}

void Touch::moveTo(bool touching, int toX, int toY)
{
    pressed = touching && !held;
    released = !touching && held;
    held = touching;
    if (!touching)
        return; // the position stays
    x = toX;
    y = toY;
    if (pressed)
    {
        startX = x;
        startY = y;
    }
}

void resetActions()
{
    actions_ = builtinTable();
    micAsked_ = micAskedBefore_ = false;
}

fx12 micLevel()
{
    micAsked_ = true;
    return muted_ ? fx12(0) : micLevel_;
}

void setMicThreshold(fx12 level) { micThreshold_ = level; }
fx12 micThreshold() { return micThreshold_; }

bool micWanted()
{
    if (micAsked_ || micAskedBefore_)
        return true;
    for (int i = 0; i < actions_.count; i++)
        if (actions_.entries[i].buttons & uint32_t(Button::Mic))
            return true;
    return false;
}

const Touch &touch()
{
    const Touch &now = useHeldOver_ ? heldOver_.touch : touch_;
    if (!muted_)
        return now;
    mutedTouch_ = now;
    mutedTouch_.held = mutedTouch_.pressed = mutedTouch_.released = false;
    return mutedTouch_;
}

const Gestures &gestures()
{
    return muted_ ? NO_GESTURES : useHeldOver_ ? heldOverGestures_.current() : gestures_.current();
}
void setGestureSettings(const GestureSettings &settings)
{
    gestures_.setSettings(settings);
    heldOverGestures_.setSettings(settings);
}
const GestureSettings &gestureSettings() { return gestures_.settings(); }

bool lidClosed() { return lid_; }
bool lidJustClosed() { return lid_ && !lidBefore_; }
bool lidJustOpened() { return !lid_ && lidBefore_; }
bool powerButtonJustPressed() { return power_ && !powerBefore_; }

void setMuted(bool muted) { muted_ = muted; }
bool muted() { return muted_; }

void update(const RawInput &raw)
{
    // Asked about this frame or the last: the microphone stays on (micWanted).
    micAskedBefore_ = micAsked_;
    micAsked_ = false;

    // The Mic button from the level: held from the threshold until below 3/4 of it.
    micLevel_ = fx12::fromRaw(raw.micLevel);
    const bool micWasHeld = held_ & uint32_t(Button::Mic);
    const int32_t release = micThreshold_.raw() * 3 / 4;
    const bool micHeld = raw.micLevel >= (micWasHeld ? release : micThreshold_.raw()) && raw.micLevel > 0;
    const uint32_t buttons = (raw.buttons & ~uint32_t(Button::Mic)) | (micHeld ? uint32_t(Button::Mic) : 0u);

    // Edges come from comparing with last frame: pressed = now and not before, etc.
    heldBefore_ = held_;
    held_ = buttons;
    lidBefore_ = lid_;
    lid_ = raw.lidClosed;
    powerBefore_ = power_;
    power_ = raw.powerPressed;

    touch_.moveTo(raw.touching, raw.touchX, raw.touchY);

    if (muted_)
        gestures_.cancel();
    else
        gestures_.update(touch_);
}

void updateHeldOver(PausableNodes nodes)
{
    playersDiffer_ = updatePlayersHeldOver(nodes);
    HeldOver &h = heldOver_;
    h.update(nodes, held_, heldBefore_, touch_);
    if (nodes != PausableNodes::Run)
    {
        if (nodes == PausableNodes::Paused)
            heldOverGestures_.cancel(); // a touch from before the pause isn't a tap when it ends in the menu
        heldOverDiffers_ = true;
        return;
    }
    if (muted_)
        heldOverGestures_.cancel();
    else
        heldOverGestures_.update(h.touch);
    // The same again once they ran twice in a row, the buttons agree, and no touch is left that began
    // while they were held (its gesture is still counted in their frames).
    if (h.ranBefore && !h.touch.held && !h.touch.released && h.sameAs(held_, heldBefore_, touch_))
        heldOverDiffers_ = false;
}

bool hasHeldOver() { return heldOverDiffers_ || playersDiffer_; }
bool usingHeldOver() { return useHeldOver_; }
void useHeldOver(bool on) { useHeldOver_ = on; }

void resetHeldOver()
{
    heldOver_ = HeldOver{};
    heldOver_.held = held_;
    heldOver_.heldBefore = heldBefore_;
    heldOver_.touch = touch_;
    heldOverDiffers_ = playersDiffer_ = false;
    resetPlayersHeldOver();
    heldOverGestures_.cancel();
    useHeldOver_ = false;
}

} // namespace input
