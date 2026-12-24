#include "duality/nodes/lockstep/local_play.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/core/random.h"

#include <cstdio>
#include <cstring>

namespace {

// The lobby's packets; the exchange's start with other letters (input_exchange.cpp).
//   hello   kind, 0, 0, 0, the player's name                      client to host
//   roster  kind, player count, your number, input delay, names   host to client
//   start   as a roster, then the seed (8) and the scene's name   host to client
constexpr uint8_t HELLO = 'h';
constexpr uint8_t ROSTER = 'r';
constexpr uint8_t START = 's';
constexpr int LOBBY_HEADER_BYTES = 4;
constexpr int NAME_BYTES = LocalPlay::MAX_PLAYER_NAME + 1;
constexpr int REPEAT_TICKS = 15; // hello, roster and start are sent this often
constexpr int LOBBY_SILENCE_TICKS = 180;

constexpr int rosterBytes(int players) { return LOBBY_HEADER_BYTES + players * NAME_BYTES; }
static_assert(rosterBytes(input::MAX_PLAYERS) + 8 + LocalPlay::MAX_SCENE_NAME + 1 <= LocalLink::MAX_PACKET_BYTES);

LocalPlay *active_ = nullptr;

void copyName(char (&to)[NAME_BYTES], const char *from) { std::snprintf(to, sizeof to, "%.*s", NAME_BYTES - 1, from); }

} // namespace

LocalPlay &LocalPlay::console()
{
    static LocalPlay play;
    return play;
}

LocalPlay *LocalPlay::active() { return active_; }

void LocalPlay::useLink(LocalLink *link, const char *gameName)
{
    link_ = link;
    gameNameHash_ = core::hashName(gameName);
}

// Consoles that would run different games don't find each other: another game, or a build with other
// actions, whose bits would mean other things.
uint32_t LocalPlay::gameId() const { return gameNameHash_ ^ input::actionTableHash(); }

void LocalPlay::host(const char *playerName, int maxPlayers, int inputDelay)
{
    leave();
    active_ = this;
    char name[NAME_BYTES];
    copyName(name, *playerName ? playerName : "Player");
    if (!link_ || !link_->host(name, maxPlayers, gameId()))
        return finish(End::Unavailable);
    hosting_ = true;
    inputDelay_ = inputDelay;
    std::memcpy(linkNames_[0], name, sizeof name);
    state_ = State::Lobby;
    updateRoster();
}

void LocalPlay::search(const char *playerName)
{
    leave();
    active_ = this;
    if (!link_ || !link_->search(gameId()))
        return finish(End::Unavailable);
    copyName(linkNames_[0], *playerName ? playerName : "Player"); // sent with each hello
    state_ = State::Searching;
}

bool LocalPlay::join(int foundHost)
{
    if (state_ != State::Searching || foundHost < 0 || foundHost >= link_->foundHostCount() ||
        !link_->join(link_->foundHost(foundHost)))
        return false;
    state_ = State::Joining;
    return true;
}

void LocalPlay::leave()
{
    if (link_)
        link_->close();
    if (state_ != State::Off)
        input::clearPlayers();
    state_ = State::Off;
    end_ = End::None;
    hosting_ = false;
    ticks_ = outOfStepTicks_ = 0;
    playerCount_ = localPlayer_ = 0;
    present_ = 0;
    std::memset(linkNames_, 0, sizeof linkNames_);
    std::memset(silentTicks_, 0, sizeof silentTicks_);
    if (active_ == this)
        active_ = nullptr;
}

bool LocalPlay::start(const char *scene)
{
    DL_ASSERT(std::strlen(scene) <= size_t(MAX_SCENE_NAME), "local play: the scene name '%s' is longer than %d characters",
              scene, MAX_SCENE_NAME);
    if (!hosting_ || state_ != State::Lobby || playerCount_ < 2)
        return false;
    link_->setJoiningAllowed(false);
    for (int linkPlayer = 1; linkPlayer < input::MAX_PLAYERS; linkPlayer++)
        if (playerOnLink(linkPlayer) < 0)
            link_->disconnect(linkPlayer); // joined, but its name hasn't come: it isn't in the roster
    std::snprintf(scene_, sizeof scene_, "%s", scene);
    seed_ = uint64_t(Random::game().next()) << 32 | Random::game().next();
    state_ = State::Starting;
    return true;
}

void LocalPlay::finish(End why)
{
    if (link_)
        link_->close();
    end_ = why;
    state_ = State::Ended;
    input::setPlayers(nullptr, 0); // nobody holds anything until leave()
}

int LocalPlay::playerOnLink(int linkPlayer) const
{
    for (int player = 0; player < playerCount_; player++)
        if (linkPlayers_[player] == linkPlayer)
            return player;
    return -1;
}

// The host's roster from the link: every connected client whose name has come, in the link's order.
void LocalPlay::updateRoster()
{
    playerCount_ = 0;
    const uint16_t connected = link_->connectedPlayers();
    for (int linkPlayer = 0; linkPlayer < input::MAX_PLAYERS; linkPlayer++)
    {
        if (!(connected >> linkPlayer & 1))
            linkNames_[linkPlayer][0] = 0;
        if (!linkNames_[linkPlayer][0])
            continue;
        linkPlayers_[playerCount_] = uint8_t(linkPlayer);
        std::memcpy(names_[playerCount_], linkNames_[linkPlayer], NAME_BYTES);
        playerCount_++;
    }
    present_ = uint16_t((1u << playerCount_) - 1);
}

void LocalPlay::receive()
{
    if (state_ == State::Off || state_ == State::Ended)
        return;
    link_->update();
    LocalLink::Packet packet;
    while (link_->receive(packet))
    {
        if (packet.size < LOBBY_HEADER_BYTES)
            continue;
        if (packet.data[0] == HELLO || packet.data[0] == ROSTER || packet.data[0] == START)
            takeLobbyPacket(packet);
        else if (state_ == State::Playing)
            exchange_.receive(hosting_ ? playerOnLink(packet.fromPlayer) : 0, packet.data, packet.size);
    }

    const LocalLink::State link = link_->state();
    if (link == LocalLink::State::Refused)
        return finish(End::Refused);
    if (link == LocalLink::State::Ended)
        return finish(End::HostLost);
    if (state_ == State::Joining && link == LocalLink::State::Joined)
        state_ = State::Lobby;
    if (state_ == State::Lobby && hosting_)
        updateRoster();
    if (state_ == State::Playing && hosting_)
        for (int player = 1; player < playerCount_; player++)
            if (!exchange_.hasLeft(player) && !(link_->connectedPlayers() >> linkPlayers_[player] & 1))
                exchange_.dropPlayer(player);
}

void LocalPlay::takeLobbyPacket(const LocalLink::Packet &packet)
{
    const uint8_t *data = packet.data;
    if (hosting_)
    {
        if (data[0] != HELLO || state_ != State::Lobby || packet.size != LOBBY_HEADER_BYTES + NAME_BYTES)
            return;
        char name[NAME_BYTES];
        std::memcpy(name, data + LOBBY_HEADER_BYTES, NAME_BYTES);
        name[NAME_BYTES - 1] = 0;
        copyName(linkNames_[packet.fromPlayer], name[0] ? name : "Player");
        silentTicks_[packet.fromPlayer] = 0;
        return;
    }
    // The link may report the answer to a join after the first roster: Joining takes it too.
    if (data[0] == HELLO || (state_ != State::Lobby && state_ != State::Joining))
        return;
    const int count = data[1];
    const int roster = rosterBytes(count);
    if (count < 1 || count > input::MAX_PLAYERS || data[2] >= count || packet.size < roster)
        return;
    silentTicks_[0] = 0;
    if (data[0] == ROSTER)
        return readRoster(data);
    const int sceneBytes = packet.size - roster - 8;
    if (sceneBytes < 1 || sceneBytes > MAX_SCENE_NAME || data[3] < 1 || data[3] > lockstep::MAX_INPUT_DELAY)
        return;
    readRoster(data);
    seed_ = 0;
    for (int i = 0; i < 8; i++)
        seed_ |= uint64_t(data[roster + i]) << (8 * i);
    std::memcpy(scene_, data + roster + 8, size_t(sceneBytes));
    scene_[sceneBytes] = 0;
    state_ = State::Starting;
}

void LocalPlay::readRoster(const uint8_t *from)
{
    playerCount_ = from[1];
    localPlayer_ = from[2];
    inputDelay_ = from[3];
    for (int player = 0; player < playerCount_; player++)
    {
        std::memcpy(names_[player], from + rosterBytes(player), NAME_BYTES);
        names_[player][NAME_BYTES - 1] = 0;
    }
    present_ = uint16_t((1u << playerCount_) - 1);
}

int LocalPlay::writeRoster(uint8_t *out, uint8_t kind, int forPlayer) const
{
    out[0] = kind;
    out[1] = uint8_t(playerCount_);
    out[2] = uint8_t(forPlayer);
    out[3] = uint8_t(inputDelay_);
    std::memcpy(out + LOBBY_HEADER_BYTES, names_, size_t(playerCount_ * NAME_BYTES));
    return rosterBytes(playerCount_);
}

void LocalPlay::beginLoading()
{
    Random::game().reseed(seed_);
    input::clearPlayers();
    const input::PlayerInput nothing[input::MAX_PLAYERS];
    input::setPlayers(nothing, present_); // ready() may ask who plays
}

void LocalPlay::sceneLoaded()
{
    lockstep::ExchangeSettings settings;
    settings.playerCount = playerCount_;
    settings.localPlayer = localPlayer_;
    settings.inputDelay = inputDelay_;
    exchange_.start(settings);
    ticks_ = 0;
    state_ = State::Playing;
}

void LocalPlay::beginFrame(const input::PlayerInput &own)
{
    const lockstep::FrameInputs *inputs = exchange_.beginFrame(own);
    DL_ASSERT(inputs, "local play: beginFrame while waiting()");
    present_ = inputs->present;
    input::setPlayers(inputs->players, inputs->present);
}

void LocalPlay::send()
{
    if (state_ == State::Lobby)
        sendLobby();
    if (state_ != State::Playing)
        return;
    uint8_t packet[LocalLink::MAX_PACKET_BYTES];
    const int size = exchange_.writePacket(packet, sizeof packet);
    if (!hosting_)
        link_->send(0, packet, size);
    else
        for (int player = 1; player < playerCount_; player++)
        {
            if (exchange_.hasLeft(player))
                continue;
            if (!exchange_.hasHeard(player) && ticks_ % REPEAT_TICKS == 0)
                sendStart(player);
            link_->send(linkPlayers_[player], packet, size);
        }
    ticks_++;
    exchange_.endTick();
    switch (exchange_.state())
    {
    case lockstep::ExchangeState::Running:
        break;
    case lockstep::ExchangeState::OutOfStep:
        outOfStepTicks_++;
        break;
    case lockstep::ExchangeState::Dropped:
        finish(End::Dropped);
        break;
    case lockstep::ExchangeState::HostLost:
        finish(End::HostLost);
        break;
    }
}

void LocalPlay::sendLobby()
{
    const bool repeat = ticks_++ % REPEAT_TICKS == 0;
    uint8_t packet[LocalLink::MAX_PACKET_BYTES];
    if (!hosting_)
    {
        if (++silentTicks_[0] > LOBBY_SILENCE_TICKS)
            return finish(End::HostLost);
        if (!repeat)
            return;
        std::memset(packet, 0, LOBBY_HEADER_BYTES);
        packet[0] = HELLO;
        std::memcpy(packet + LOBBY_HEADER_BYTES, linkNames_[0], NAME_BYTES);
        link_->send(0, packet, LOBBY_HEADER_BYTES + NAME_BYTES);
        return;
    }
    const uint16_t connected = link_->connectedPlayers();
    for (int linkPlayer = 1; linkPlayer < input::MAX_PLAYERS; linkPlayer++)
    {
        if (!(connected >> linkPlayer & 1))
            silentTicks_[linkPlayer] = 0;
        else if (++silentTicks_[linkPlayer] > LOBBY_SILENCE_TICKS)
            link_->disconnect(linkPlayer);
    }
    if (repeat)
        for (int player = 1; player < playerCount_; player++)
            link_->send(linkPlayers_[player], packet, writeRoster(packet, ROSTER, player));
}

void LocalPlay::sendStart(int player)
{
    uint8_t packet[LocalLink::MAX_PACKET_BYTES];
    int size = writeRoster(packet, START, player);
    for (int i = 0; i < 8; i++)
        packet[size++] = uint8_t(seed_ >> (8 * i));
    const size_t sceneBytes = std::strlen(scene_);
    std::memcpy(packet + size, scene_, sceneBytes);
    link_->send(linkPlayers_[player], packet, size + int(sceneBytes));
}
