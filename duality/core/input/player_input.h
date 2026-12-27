// Each player's input in a game several consoles play together (C3a, docs/console-plan.md).
//
// In lockstep play every console runs the whole game, so a player's script asks for its own player's
// input, whichever console that is:
//
//     const input::Player &in = input::player(playerNumber);
//     velocity.x = in.axis("left", "right") * speed;
//     if (in.pressed("jump")) ...
//
// The loop fills the players in before each frame (setPlayers), from inputs every console received.
// input::held() and the rest stay this console's own, for its menus and HUD: used for game state, they
// would make the consoles' games differ. With no session, player 0 is this console and there is no
// other, so the same script works alone.

#pragma once

#include "duality/core/input/held_over.h"
#include "duality/core/input/input.h"

#include <cstdint>

namespace input {

constexpr int MAX_PLAYERS = 16; // dswifi's limit: a host and 15 clients
constexpr int MAX_SHARED_ACTIONS = 32; // PlayerInput::actions' bits

// What one player holds on one frame, as the consoles send it.
struct PlayerInput
{
    uint32_t actions = 0; // one bit per action, in the order of the action table
    bool touching = false;
    uint8_t touchX = 0, touchY = 0; // bottom-screen pixels; 0 when not touching

    bool operator==(const PlayerInput &) const = default;
};

/// One player's input this frame, in a game several consoles play together: `input::player(n)`.
///
/// It answers as `input::` does for the console itself, for any player's console. Only actions and the
/// stylus are shared: not single buttons, gestures or the microphone's level.
class Player
{
public:
    /// Whether the player is in the game this frame. Player 0 always is when playing alone.
    bool isPresent() const;
    /// True while any of the action's buttons is down.
    bool held(Action a) const;
    /// True on the frame the first of the action's buttons went down.
    bool pressed(Action a) const;
    /// True on the frame the last of the action's buttons went up.
    bool released(Action a) const;
    /// One axis from two actions: 1 while only `positive` is held, -1 while only `negative` is.
    fx12 axis(Action negative, Action positive) const;
    /// A direction from four actions, shortened to length 1 on a diagonal. y grows downward.
    Vector2 vector(Action negativeX, Action positiveX, Action negativeY, Action positiveY) const;
    /// The player's stylus.
    const Touch &touch() const;

private:
    friend void setPlayers(const PlayerInput *inputs, uint16_t present);
    friend void clearPlayers();
    friend bool updatePlayersHeldOver(PausableNodes nodes);
    friend void resetPlayersHeldOver();
    bool isThisConsole() const; // playing alone, and this is player 0
    uint32_t heldNow() const;
    uint32_t heldLast() const;

    uint32_t held_ = 0, heldBefore_ = 0;
    bool present_ = false;
    Touch touch_;
    HeldOver heldOver_; // what the pausable nodes read
};

/// Player `n`'s input this frame (0 is the host). Alone, player 0 is this console and the others
/// hold nothing.
const Player &player(int n);

// --- Engine-internal -----------------------------------------------------------

// What this console holds now, to send to the others. Not muted: every console mutes on its own.
PlayerInput thisConsolesInput();
// The frame's inputs of all MAX_PLAYERS players; bit p of `present`: player p is in the game.
void setPlayers(const PlayerInput *inputs, uint16_t present);
void clearPlayers(); // back to playing alone
// Called by updateHeldOver(), for the players' second states. Whether one differs from the player's own
// this frame: it depends on the shared inputs alone, so every console answers alike.
bool updatePlayersHeldOver(PausableNodes nodes);
void resetPlayersHeldOver();

} // namespace input
