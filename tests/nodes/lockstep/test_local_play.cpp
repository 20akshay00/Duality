// Tests for nodes/lockstep/local_play.h: from the lobby to the end, over the PC's link, with several
// consoles in one process. The frame loop's part is played by Station::tick. What runs per process
// (input::player's edges, Random::game()) is shared by the stations, so the "game" here only adds up
// what each player holds.

#include "duality/core/random.h"
#include "duality/nodes/lockstep/local_play.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/platform/pc/local_link/udp_link.h"
#include "tests/check.h"

#include <chrono>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Station
{
    UdpLink link;
    LocalPlay play;
    bool on = true;
    std::string loaded;       // the scene
    uint64_t randomAtLoad = 0;
    uint32_t state = 0;       // the "game"
    int frames = 0;
    uint16_t lastPresent = 0;

    explicit Station(const std::string &game) { play.useLink(&link, game.c_str()); }
    ~Station() { play.leave(); }

    void tick()
    {
        if (!on)
            return;
        play.receive();
        if (play.waiting())
        {
            play.send();
            return;
        }
        if (play.playing())
        {
            input::PlayerInput own;
            own.actions = uint32_t(play.localPlayer() + 1) << (frames % 3);
            play.beginFrame(own);
            play.send();
            for (int player = 0; player < input::MAX_PLAYERS; player++)
                if (input::player(player).held("ui_accept"))
                    state = state * 31 + uint32_t(player);
            lastPresent = 0;
            for (int player = 0; player < play.playerCount(); player++)
                lastPresent |= uint16_t(uint16_t(input::player(player).isPresent()) << player);
            frames++;
            if (play.playing() && play.checksumDue())
                play.reportChecksum(state);
            if (play.playing()) // send() may end the session
                play.endFrame();
        }
        else
            play.send();
        if (play.sceneToLoad())
        {
            loaded = play.sceneToLoad();
            play.beginLoading();
            randomAtLoad = Random::game().state();
            play.sceneLoaded();
        }
    }
};

std::string freshGame()
{
    static std::random_device random; // another worktree's tests may run at the same time
    return "game" + std::to_string(random());
}

template <class Done>
bool runUntil(std::initializer_list<Station *> stations, Done done)
{
    for (int i = 0; i < 3000; i++)
    {
        for (Station *station : stations)
            station->tick();
        if (done())
            return true;
        if (i % 32 == 31) // a loopback packet arrives at once; Windows rounds each sleep up to a tick
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

bool joinLobby(Station &host, Station &client, const char *name)
{
    client.play.search(name);
    return runUntil({&host, &client}, [&] { return client.play.hostCount() > 0; }) && client.play.join(0) &&
           runUntil({&host, &client}, [&] {
               return client.play.state() == LocalSessionState::Lobby && client.play.playerCount() > 1;
           });
}

} // namespace

TEST(local_play_goes_from_the_lobby_into_the_same_game)
{
    const std::string game = freshGame();
    Station host(game), first(game), second(game);
    host.play.host("Akko", 4, 3);
    CHECK(host.play.playerCount() == 1);
    CHECK(!host.play.start("level")); // nobody else yet
    CHECK(joinLobby(host, first, "Sucy"));
    CHECK(joinLobby(host, second, "Lotte Jansson")); // cut to 10
    CHECK(runUntil({&host, &first, &second}, [&] { return first.play.playerCount() == 3; }));
    for (Station *station : {&host, &first, &second})
    {
        CHECK(std::strcmp(station->play.playerName(0), "Akko") == 0);
        CHECK(std::strcmp(station->play.playerName(1), "Sucy") == 0);
        CHECK(std::strcmp(station->play.playerName(2), "Lotte Jans") == 0);
    }
    CHECK(first.play.localPlayer() == 1 && second.play.localPlayer() == 2);

    CHECK(!first.play.start("level")); // the host's to do
    pausing::setPaused(true); // left over from a menu
    pausing::setSlowMotion(3);
    CHECK(host.play.start("level"));
    CHECK(runUntil({&host, &first, &second}, [&] { return first.frames >= 100 && second.frames >= 100; }));
    CHECK(host.loaded == "level" && first.loaded == "level" && second.loaded == "level");
    CHECK(host.randomAtLoad == first.randomAtLoad && host.randomAtLoad == second.randomAtLoad);
    CHECK(!pausing::paused() && pausing::slowMotion() == 1);
    CHECK(host.lastPresent == 0b111);
    CHECK(host.play.outOfStepFrame() == lockstep::NO_FRAME);
}

TEST(local_play_numbers_players_without_gaps)
{
    const std::string game = freshGame();
    Station host(game), first(game), second(game);
    host.play.host("Host", 4, 2);
    CHECK(joinLobby(host, first, "First"));
    CHECK(joinLobby(host, second, "Second"));
    first.play.leave();
    CHECK(runUntil({&host, &second}, [&] { return second.play.playerCount() == 2; }));
    CHECK(second.play.localPlayer() == 1 && second.link.localPlayer() == 2);
    CHECK(host.play.start("level"));
    CHECK(runUntil({&host, &second}, [&] { return second.frames >= 50 && host.frames >= 50; }));
}

TEST(local_play_goes_on_when_a_client_leaves_and_ends_when_the_host_does)
{
    const std::string game = freshGame();
    Station host(game), first(game), second(game);
    host.play.host("Host", 4, 3);
    CHECK(joinLobby(host, first, "First"));
    CHECK(joinLobby(host, second, "Second"));
    CHECK(host.play.start("level"));
    CHECK(runUntil({&host, &first, &second}, [&] { return second.frames >= 50; }));
    first.play.leave();
    CHECK(first.play.state() == LocalSessionState::Off);
    const int before = second.frames;
    CHECK(runUntil({&host, &second}, [&] { return second.frames >= before + 30; }));
    CHECK(host.lastPresent == 0b101 && second.lastPresent == 0b101);
    CHECK(second.play.playerCount() == 3 && !second.play.isPresent(1)); // the numbers stay

    host.play.leave();
    CHECK(runUntil({&second}, [&] { return second.play.state() == LocalSessionState::Ended; }));
    CHECK(second.play.end() == LocalSessionEnd::HostLost);
}

// Its console loses two packets in three, at random: a pattern could always lose the same one of a repeat.
struct LossyLink : UdpLink
{
    std::minstd_rand random{1};
    bool receive(Packet &packet) override
    {
        while (UdpLink::receive(packet))
            if (random() % 3 == 0)
                return true;
        return false;
    }
};

TEST(local_play_starts_with_every_name_though_packets_are_lost)
{
    // 13 names take two packets, and the start must wait for both.
    const std::string game = freshGame();
    Station host(game);
    host.play.host("Player 0", 16, 3);
    LossyLink lossy;
    std::vector<std::unique_ptr<Station>> clients;
    for (int player = 1; player < 13; player++)
    {
        clients.push_back(std::make_unique<Station>(game));
        const std::string name = "Player " + std::to_string(player);
        if (player == 12)
            clients.back()->play.useLink(&lossy, game.c_str());
        clients.back()->play.search(name.c_str());
    }
    const auto everyone = [&](auto done) {
        for (int i = 0; i < 6000; i++)
        {
            host.tick();
            for (auto &client : clients)
                client->tick();
            if (done())
                return true;
            if (i % 32 == 31)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    for (size_t i = 0; i < clients.size(); i++)
    {
        Station &client = *clients[i];
        CHECK(everyone([&] { return client.play.hostCount() > 0; }) && client.play.join(0));
        CHECK(everyone([&] { return host.play.playerCount() == int(i) + 2; }));
    }
    CHECK(host.play.start("level"));
    CHECK(everyone([&] { return clients.back()->frames >= 40 && clients.front()->frames >= 40; }));
    for (auto &client : clients)
    {
        CHECK(client->play.playerCount() == 13);
        for (int player = 0; player < 13; player++)
            CHECK(std::string(client->play.playerName(player)) == "Player " + std::to_string(player));
    }
    CHECK(host.play.outOfStepFrame() == lockstep::NO_FRAME);
}

TEST(local_play_notices_silence_in_the_lobby)
{
    const std::string game = freshGame();
    Station host(game), first(game), second(game);
    host.play.host("Host", 4, 3);
    CHECK(joinLobby(host, first, "First"));
    CHECK(joinLobby(host, second, "Second"));
    first.on = false; // switched off, with no goodbye
    CHECK(runUntil({&host, &second}, [&] { return host.play.playerCount() == 2; }));
    host.on = false;
    CHECK(runUntil({&second}, [&] { return second.play.end() == LocalSessionEnd::HostLost; }));
}

TEST(local_play_refuses_once_the_lobby_is_full)
{
    const std::string game = freshGame();
    Station host(game), first(game), second(game);
    host.play.host("Host", 2, 3);
    CHECK(joinLobby(host, first, "First"));
    second.play.search("Second");
    CHECK(runUntil({&host, &first, &second}, [&] { return second.play.hostCount() > 0; }));
    CHECK(second.play.foundHost(0).players == 2);
    CHECK(second.play.join(0));
    CHECK(runUntil({&host, &first, &second}, [&] { return second.play.state() == LocalSessionState::Ended; }));
    CHECK(second.play.end() == LocalSessionEnd::Refused);
}

TEST(local_play_reports_games_that_differ_on_every_console)
{
    const std::string game = freshGame();
    Station host(game), client(game);
    host.play.host("Host", 2, 3);
    CHECK(joinLobby(host, client, "Client"));
    CHECK(host.play.start("level"));
    CHECK(runUntil({&host, &client}, [&] { return client.frames >= 40; }));
    client.state++;
    CHECK(runUntil({&host, &client}, [&] {
        return host.play.outOfStepFrame() != lockstep::NO_FRAME && client.play.outOfStepFrame() != lockstep::NO_FRAME;
    }));
    CHECK(host.play.outOfStepFrame() == client.play.outOfStepFrame());
    CHECK(host.play.outOfStepPlayer() == 1 && client.play.outOfStepPlayer() == 1);
}

TEST(local_play_without_a_link_ends_as_unavailable)
{
    LocalPlay play; // the DS, until step 4
    play.host("Nobody", 4, 3);
    CHECK(play.state() == LocalSessionState::Ended && play.end() == LocalSessionEnd::Unavailable);
    play.search("Nobody");
    CHECK(play.state() == LocalSessionState::Ended && play.hostCount() == 0);
    CHECK(!play.join(0));
    play.receive();
    play.send();
    play.leave();
    CHECK(play.state() == LocalSessionState::Off && LocalPlay::active() == nullptr);
}
