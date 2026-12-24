// LocalPlay: this console's part in a game played over local wireless, from the lobby to the end (C3a,
// docs/console-plan.md). It joins the link (platform/local_link.h), the lobby's messages and the
// lockstep exchange (input_exchange.h). There is one per console, and it outlives scenes: the lobby's
// scene is unloaded when the game's starts. Games use it through the LocalSession node.
//
// The frame loop (app.cpp, through lockstep_loop.h), once per display frame while active():
//
//     play->receive();
//     if (play->waiting()) { show the same picture; play->send(); continue; }   // an input is missing
//     ... input::update ...
//     if (play->playing()) play->beginFrame(input::thisConsolesInput());        // fills input::player(n)
//     play->send();                                                             // may end the session
//     ... the frame ...
//     if (play->playing()) play->endFrame(the screens' roots);                  // the checksum, when due
//     if (play->sceneToLoad()) { play->beginLoading(); ... load it ...; play->sceneLoaded(); }
//
// The start: the host sends every client the players' names, the scene and a seed, again and again
// until the client's first input packet shows that it has loaded the scene. Every console seeds
// Random::game() alike just before it loads. The names may take two packets, and a client starts only
// once it holds them all: a scene that shows them must be the same everywhere.

#pragma once

#include "duality/nodes/lockstep/input_exchange.h"
#include "duality/nodes/lockstep/lockstep_loop.h"
#include "duality/platform/local_link.h"

#include <cstdint>

/// Where a console is in a game played over local wireless.
enum class LocalSessionState : uint8_t
{
    /// Not connected, and not trying to be.
    Off,
    /// Looking for hosts nearby.
    Searching,
    /// Asked a host to let this console in; no answer yet.
    Joining,
    /// In a lobby, as its host or as a client, until the host starts the game.
    Lobby,
    /// The host has started the game; the scene loads at the end of this frame.
    Starting,
    /// In the game.
    Playing,
    /// Over: `endReason()` says why. `leave()` goes back to Off.
    Ended
};

/// Why a session ended.
enum class LocalSessionEnd : uint8_t
{
    /// It hasn't.
    None,
    /// The console can't play over local wireless: on the DS, a debug build, or a game with no
    /// `LocalSession` in any scene.
    Unavailable,
    /// The host is full or has started its game.
    Refused,
    /// The host left, or nothing was heard from it for too long.
    HostLost,
    /// The host went on without this console, after hearing nothing from it for too long.
    Dropped
};

class LocalPlay : public LockstepLoop
{
public:
    static constexpr int MAX_PLAYER_NAME = 10; // the length of a name in the console's settings
    static constexpr int MAX_SCENE_NAME = 47;

    using State = LocalSessionState;
    using End = LocalSessionEnd;

    LocalPlay() = default;
    LocalPlay(const LocalPlay &) = delete;
    LocalPlay &operator=(const LocalPlay &) = delete;

    static LocalPlay &console(); // this console's

    // The console's link, from the program's entry point (tests: each LocalPlay its own), and the game's
    // name, which keeps different games apart. Without a link, host() and search() end as Unavailable.
    void useLink(LocalLink *link, const char *gameName);

    void host(const char *playerName, int maxPlayers, int inputDelay);
    void search(const char *playerName);
    bool join(int foundHost); // an index into link's found hosts
    void leave();
    // The host's, with at least one client in the lobby. Every console then loads the scene.
    bool start(const char *scene);

    void receive() override;
    bool waiting() const override { return state_ == State::Playing && !exchange_.frameReady(); }
    void beginFrame(const input::PlayerInput &own) override;
    void endFrame(const Node *mainRoot, const Node *subRoot) override;
    // endFrame's two parts, for tests whose game is not a tree.
    bool checksumDue() const { return exchange_.checksumDue(); }
    void reportChecksum(uint32_t checksum) { exchange_.reportChecksum(checksum); }
    void endFrame() { exchange_.endFrame(); }
    void send() override;

    const char *sceneToLoad() const override { return state_ == State::Starting ? scene_ : nullptr; }
    void beginLoading() override;
    void sceneLoaded() override;

    State state() const { return state_; }
    End end() const { return end_; }
    bool playing() const override { return state_ == State::Playing; }
    bool hosting() const { return hosting_; }
    int hostCount() const { return state_ == State::Searching ? link_->foundHostCount() : 0; }
    const LocalLink::FoundHost &foundHost(int index) const { return link_->foundHost(index); }

    // In the lobby and in the game: players 0 to playerCount() - 1. In a game the numbers and names
    // stay, and isPresent() turns false when a player leaves, on the same frame on every console.
    int playerCount() const { return playerCount_; }
    int localPlayer() const { return localPlayer_; }
    const char *playerName(int player) const { return names_[player]; }
    bool isPresent(int player) const { return present_ >> player & 1; }

    // The consoles' games differ (a checksum didn't match), and every console has been told: the game
    // must stop. The frame, or lockstep::NO_FRAME.
    uint32_t outOfStepFrame() const override
    {
        return outOfStepTicks_ >= OUT_OF_STEP_NOTICE_TICKS ? exchange_.outOfStepFrame() : lockstep::NO_FRAME;
    }
    int outOfStepPlayer() const override { return exchange_.outOfStepPlayer(); }

private:
    static constexpr int OUT_OF_STEP_NOTICE_TICKS = 30; // the host tells the others before it stops

    void finish(End why);
    void takeLobbyPacket(const LocalLink::Packet &packet);
    void readRoster(const uint8_t *data, int size);
    void readStart(const uint8_t *data, int size);
    void updateRoster();
    void sendRoster(int player);
    void sendLobby();
    void sendStart(int player);
    int playerOnLink(int linkPlayer) const; // -1 if none

    uint32_t gameId() const;

    LocalLink *link_ = nullptr;
    uint32_t gameNameHash_ = 0;
    State state_ = State::Off;
    End end_ = End::None;
    bool hosting_ = false;
    int inputDelay_ = 3;
    int ticks_ = 0;

    int playerCount_ = 0;
    int localPlayer_ = 0;
    uint16_t present_ = 0;
    char names_[input::MAX_PLAYERS][MAX_PLAYER_NAME + 1] = {};
    uint8_t rosterVersion_ = 0; // the host's changes with the names; a client's is the one it reads
    uint16_t namesHeld_ = 0;    // a client's: bit p, player p's name of that version has come

    // The host's: players are numbered without gaps, link numbers may have some.
    uint8_t linkPlayers_[input::MAX_PLAYERS] = {}; // each player's number on the link
    char linkNames_[input::MAX_PLAYERS][MAX_PLAYER_NAME + 1] = {}; // "" until its first message
    int silentTicks_[input::MAX_PLAYERS] = {}; // in the lobby; a client counts the host's, at 0

    char scene_[MAX_SCENE_NAME + 1] = "";
    uint64_t seed_ = 0;
    int outOfStepTicks_ = 0;
    lockstep::InputExchange exchange_;
};
