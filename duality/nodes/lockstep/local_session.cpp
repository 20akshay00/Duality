#include "duality/nodes/lockstep/local_session.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/platform/os.h"

DL_TYPE(LocalSession,
        DL_FIELD(gameScene),
        DL_FIELD(maxPlayers),
        DL_FIELD(inputDelay),
        DL_SIGNAL(hostsChanged),
        DL_SIGNAL(joined),
        DL_SIGNAL(playersChanged),
        DL_SIGNAL(playerLeft),
        DL_SIGNAL(ended),
        DL_METHOD(hostGame),
        DL_METHOD(searchGames),
        DL_METHOD(joinGame),
        DL_METHOD(startGame),
        DL_METHOD(leave));

namespace {

LocalPlay &play() { return LocalPlay::console(); }

uint32_t mixed(uint32_t hash, uint32_t value) { return (hash ^ value) * 16777619u; }

} // namespace

void LocalSession::useLink(LocalLink &link, const char *gameName) { play().useLink(&link, gameName); }

void LocalSession::hostGame() { play().host(os::userName(), maxPlayers, inputDelay); }
void LocalSession::searchGames() { play().search(os::userName()); }
void LocalSession::joinGame(int index) { play().join(index); }
void LocalSession::leave() { play().leave(); }

void LocalSession::startGame()
{
    // Found here, on the console whose player pressed start, rather than on all of them.
    DL_ASSERT(scenes::find(gameScene), "LocalSession '%s': there is no scene '%s' (gameScene)", name(), gameScene);
    play().start(gameScene);
}

LocalSessionState LocalSession::state() const { return play().state(); }
LocalSessionEnd LocalSession::endReason() const { return play().end(); }
bool LocalSession::isHost() const { return play().hosting(); }

int LocalSession::hostCount() const { return play().hostCount(); }

const char *LocalSession::hostName(int index) const
{
    DL_ASSERT(index >= 0 && index < hostCount(), "LocalSession: there is no host %d (of %d)", index, hostCount());
    return play().foundHost(index).name;
}

int LocalSession::hostPlayers(int index) const
{
    DL_ASSERT(index >= 0 && index < hostCount(), "LocalSession: there is no host %d (of %d)", index, hostCount());
    return play().foundHost(index).players;
}

int LocalSession::playerCount() const { return play().playerCount(); }
int LocalSession::localPlayer() const { return play().localPlayer(); }

const char *LocalSession::playerName(int player) const
{
    DL_ASSERT(player >= 0 && player < playerCount(), "LocalSession: there is no player %d (of %d)", player, playerCount());
    return play().playerName(player);
}

LocalSession::Seen LocalSession::look()
{
    Seen now;
    now.state = play().state();
    for (int i = 0; i < play().hostCount(); i++)
    {
        const LocalLink::FoundHost &host = play().foundHost(i);
        now.hosts = mixed(mixed(mixed(now.hosts, core::hashName(host.name)), host.players), host.address);
    }
    for (int i = 0; i < play().playerCount(); i++)
    {
        now.players = mixed(mixed(now.players, core::hashName(play().playerName(i))), uint32_t(i) + 1);
        now.present |= uint16_t(uint16_t(play().isPresent(i)) << i);
    }
    return now;
}

void LocalSession::engineEnterTree() { seen_ = look(); } // what happened before isn't news

void LocalSession::engineProcess()
{
    const Seen before = seen_;
    const Seen now = seen_ = look(); // first: a handler may change the session
    if (now.state == LocalSessionState::Searching && now.hosts != before.hosts)
        hostsChanged.emit();
    if (now.state == LocalSessionState::Lobby)
    {
        if (before.state != LocalSessionState::Lobby && !play().hosting())
            joined.emit();
        if (now.players != before.players)
            playersChanged.emit();
    }
    if (now.state == LocalSessionState::Playing && before.state == LocalSessionState::Playing)
        for (int player = 0; player < play().playerCount(); player++)
            if ((before.present & ~now.present) >> player & 1)
                playerLeft.emit(player);
    if (now.state == LocalSessionState::Ended && before.state != LocalSessionState::Ended)
        ended.emit();
}
