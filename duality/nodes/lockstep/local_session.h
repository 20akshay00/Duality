// LocalSession: a scene's hold on a game several consoles play over local wireless (C3a,
// docs/console-plan.md). The session itself is the console's (local_play.h) and outlives scenes: the
// lobby's scene has one of these to find players and start, the game's scene one to hear who leaves.

#pragma once

#include "duality/nodes/lockstep/local_play.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/signal.h"

/// Plays one game on several consoles near each other, over local wireless: one hosts, the others join.
///
/// Every console runs the whole game, from every player's input, so nothing in the game is sent or
/// copied. A script reads its own player's input, whichever console that is:
///
///     const input::Player &in = input::player(playerNumber);   // 0 is the host
///     velocity.x = in.axis("left", "right") * speed;
///
/// A lobby scene finds the players and starts the game's scene on all consoles at once:
///
///     session->hostGame();                  // one console
///     session->searchGames();               // the others: hostsChanged, then
///     session->joinGame(0);
///     session->startGame();                 // the host: loads gameScene everywhere
///
/// The consoles must compute exactly the same game. So game code must not use this console's own
/// input (`input::held`), its clock, name, battery or microphone, nor saved data that differs, for
/// anything but what it shows its own player; and what it shows only its own player (a camera that
/// follows them, a HUD) goes in the group `local_view`. Random numbers come from `Random::game()`,
/// which starts alike everywhere. A pause menu opens on `input::player(n)`, for all players at once: a pause
/// on one console alone would hold only its own game. The game starts unpaused, at normal speed. The consoles compare their games several times a second, and stop
/// with a message if they differ.
///
/// The session lasts through scene changes, until `leave()` or its end. From the game's scene on,
/// every console changes scenes by itself, at the same moment, as in any game. While playing, closing
/// the lid does nothing.
///
/// On the PC, games running side by side find each other. On the DS, a game gets its wireless code by
/// having a LocalSession in one of its scenes; one made only by a script finds nobody.
class LocalSession : public Node
{
    DL_NODE(LocalSession, Node)

public:
    // The console's radio and the game's name, from the DS program's start. The converter writes the
    // call into scenes.cpp when a scene has a LocalSession; it is what links the DS's wireless code.
    static void useLink(LocalLink &link, const char *gameName);

    /// The scene `startGame()` loads on every console, in place of what is on both screens.
    const char *gameScene = "";
    /// The most players a hosted game takes, the host included.
    /// @range 2 16
    int maxPlayers = 4;
    /// How many frames after a button is pressed the game acts on it, on every console. More hides a
    /// weaker connection; less feels quicker. The host's counts.
    /// @range 1 8
    int inputDelay = 3;

    /// Emitted while searching, when a host appears, changes or goes: read `hostCount()` again.
    Signal<> hostsChanged;
    /// Emitted when this console is in the host's lobby.
    Signal<> joined;
    /// Emitted in the lobby when a player comes or goes: read `playerCount()` and the names again.
    Signal<> playersChanged;
    /// Emitted in the game when a player has left, with their number, on the same frame on every
    /// console. Their input is empty from this frame on.
    Signal<int> playerLeft;
    /// Emitted when the session has ended without `leave()`; `endReason()` says why.
    Signal<> ended;

    /// Opens a lobby others can join, under the console's owner's name.
    void hostGame();
    /// Looks for lobbies nearby, until `joinGame()` or `leave()`.
    void searchGames();
    /// Asks host number `index` (0 to `hostCount()` - 1) to let this console in: `joined` or `ended` follows.
    void joinGame(int index);
    /// The host: closes the lobby and loads `gameScene` on every console. Nothing happens on a client,
    /// or with nobody else in the lobby.
    void startGame();
    /// Leaves the session, whatever its state; the others play on, unless this is the host.
    void leave();

    /// Where this console is in the session.
    LocalSessionState state() const;
    /// Why the session ended.
    LocalSessionEnd endReason() const;
    /// Whether this console is the host.
    bool isHost() const;

    /// While searching: how many hosts are there.
    int hostCount() const;
    /// A host's name.
    const char *hostName(int index) const;
    /// How many players a host's lobby has, the host included.
    int hostPlayers(int index) const;

    /// How many players the lobby or the game has, those who left the game included.
    int playerCount() const;
    /// A player's name.
    const char *playerName(int player) const;
    /// This console's player number; the host is 0.
    int localPlayer() const;

protected:
    void engineEnterTree() override;
    void engineProcess() override;

private:
    // What the signals were last emitted for.
    struct Seen
    {
        LocalSessionState state = LocalSessionState::Off;
        uint32_t hosts = 0;   // a hash of the list
        uint32_t players = 0; // likewise
        uint16_t present = 0;
    };
    static Seen look();
    Seen seen_;
};
