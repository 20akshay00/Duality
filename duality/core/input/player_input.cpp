#include "duality/core/input/player_input.h"

#include "duality/core/assert.h"

namespace input {

namespace {
Player players_[MAX_PLAYERS];
bool together_ = false; // setPlayers fills players_; false: playing alone

uint32_t bitOf(Action a) { return 1u << actionIndex(a); }
const Touch NO_TOUCH{};
} // namespace

const Player &player(int n)
{
    DL_ASSERT(n >= 0 && n < MAX_PLAYERS, "input::player(%d): players are 0 to %d", n, MAX_PLAYERS - 1);
    return players_[n];
}

bool Player::isThisConsole() const { return !together_ && this == players_; }

uint32_t Player::heldNow() const { return usingHeldOver() ? heldOver_.held : held_; }
uint32_t Player::heldLast() const { return usingHeldOver() ? heldOver_.heldBefore : heldBefore_; }

bool Player::isPresent() const { return isThisConsole() || present_; }

bool Player::held(Action a) const
{
    if (isThisConsole())
        return input::held(a);
    return (heldNow() & bitOf(a)) && !muted();
}

bool Player::pressed(Action a) const
{
    if (isThisConsole())
        return input::pressed(a);
    return (heldNow() & ~heldLast() & bitOf(a)) && !muted();
}

bool Player::released(Action a) const
{
    if (isThisConsole())
        return input::released(a);
    return (heldLast() & ~heldNow() & bitOf(a)) && !muted();
}

fx12 Player::axis(Action negative, Action positive) const { return fx12(int(held(positive)) - int(held(negative))); }

Vector2 Player::vector(Action negativeX, Action positiveX, Action negativeY, Action positiveY) const
{
    const Vector2 v{axis(negativeX, positiveX), axis(negativeY, positiveY)};
    return v.lengthSquared() > fx12(1) ? v.normalized() : v;
}

const Touch &Player::touch() const
{
    if (isThisConsole())
        return input::touch();
    return muted() ? NO_TOUCH : usingHeldOver() ? heldOver_.touch : touch_;
}

PlayerInput thisConsolesInput()
{
    PlayerInput out;
    out.actions = heldActions();
    if (const Touch &t = touch(); t.held)
    {
        out.touching = true;
        out.touchX = uint8_t(t.x);
        out.touchY = uint8_t(t.y);
    }
    return out;
}

void setPlayers(const PlayerInput *inputs, uint16_t present)
{
    together_ = true;
    for (int i = 0; i < MAX_PLAYERS; i++)
    {
        Player &p = players_[i];
        p.present_ = present >> i & 1;
        const PlayerInput in = p.present_ ? inputs[i] : PlayerInput();
        p.heldBefore_ = p.held_;
        p.held_ = in.actions;
        p.touch_.moveTo(in.touching, in.touchX, in.touchY);
    }
}

void clearPlayers()
{
    together_ = false;
    for (Player &p : players_)
        p = Player();
}

bool updatePlayersHeldOver(PausableNodes nodes)
{
    bool differs = false;
    if (together_)
        for (Player &p : players_)
        {
            p.heldOver_.update(nodes, p.held_, p.heldBefore_, p.touch_);
            differs |= !p.heldOver_.sameAs(p.held_, p.heldBefore_, p.touch_);
        }
    return differs;
}

void resetPlayersHeldOver()
{
    for (Player &p : players_)
    {
        p.heldOver_ = HeldOver();
        p.heldOver_.held = p.held_;
        p.heldOver_.heldBefore = p.heldBefore_;
        p.heldOver_.touch = p.touch_;
    }
}

} // namespace input
