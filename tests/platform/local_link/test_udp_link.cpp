// Tests for platform/pc/local_link/udp_link.h: real sockets on 127.0.0.1, several links in one process.

#include "duality/platform/pc/local_link/udp_link.h"
#include "tests/check.h"

#include <chrono>
#include <cstring>
#include <random>
#include <thread>

namespace {

// A game of its own per run: another worktree's tests may run at the same time.
uint32_t freshGameId()
{
    static std::random_device random;
    return random();
}

// Updates every link until `done` (true) or about two seconds have passed.
template <class Done>
bool runUntil(std::initializer_list<UdpLink *> links, Done done)
{
    for (int i = 0; i < 2000; i++)
    {
        for (UdpLink *link : links)
        {
            link->update();
            UdpLink::Packet packet;
            while (link->receive(packet))
            {
            }
        }
        if (done())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

bool findAndJoin(UdpLink &host, UdpLink &client, uint32_t gameId)
{
    return client.search(gameId) && runUntil({&host, &client}, [&] { return client.foundHostCount() > 0; }) &&
           client.join(client.foundHost(0)) &&
           runUntil({&host, &client}, [&] { return client.state() != UdpLink::State::Joining; });
}

bool receiveSoon(UdpLink &link, UdpLink::Packet &packet)
{
    for (int i = 0; i < 2000; i++)
    {
        if (link.receive(packet))
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

} // namespace

TEST(udp_link_finds_a_host_joins_and_carries_packets_both_ways)
{
    const uint32_t game = freshGameId();
    UdpLink host, first, second;
    CHECK(host.host("Akko", 4, game));
    CHECK(findAndJoin(host, first, game));
    CHECK(findAndJoin(host, second, game));
    CHECK(second.foundHostCount() == 1 && std::strcmp(second.foundHost(0).name, "Akko") == 0);
    CHECK(second.foundHost(0).players == 2 && second.foundHost(0).maxPlayers == 4);
    CHECK(first.state() == UdpLink::State::Joined && first.localPlayer() == 1);
    CHECK(second.state() == UdpLink::State::Joined && second.localPlayer() == 2);
    CHECK(host.connectedPlayers() == 0b111);

    uint8_t largest[UdpLink::MAX_PACKET_BYTES];
    for (int i = 0; i < UdpLink::MAX_PACKET_BYTES; i++)
        largest[i] = uint8_t(i * 7);
    UdpLink::Packet packet;
    CHECK(host.sendMessage(2, largest, sizeof largest));
    CHECK(receiveSoon(second, packet));
    CHECK(packet.fromPlayer == 0 && packet.size == int(sizeof largest));
    CHECK(std::memcmp(packet.data, largest, sizeof largest) == 0);

    CHECK(first.sendMessage(0, largest, 5));
    CHECK(receiveSoon(host, packet));
    CHECK(packet.fromPlayer == 1 && packet.size == 5);

    CHECK(!first.sendMessage(2, largest, 5)); // clients reach the host only, as on the radio
    CHECK(!host.sendMessage(3, largest, 5));  // nobody there

    CHECK(host.sendFrame(largest, 7)); // one call, every client
    CHECK(receiveSoon(first, packet) && packet.fromPlayer == 0 && packet.size == 7);
    CHECK(receiveSoon(second, packet) && packet.fromPlayer == 0 && packet.size == 7);
    CHECK(second.sendFrame(largest, 9));
    CHECK(receiveSoon(host, packet) && packet.fromPlayer == 2 && packet.size == 9);
}

TEST(udp_link_refuses_when_full_and_hides_a_closed_lobby)
{
    const uint32_t game = freshGameId();
    UdpLink host, first, second;
    CHECK(host.host("Full", 2, game));
    CHECK(findAndJoin(host, first, game));
    CHECK(findAndJoin(host, second, game));
    CHECK(second.state() == UdpLink::State::Refused);

    host.setJoiningAllowed(false);
    CHECK(second.search(game));
    for (int i = 0; i < 40; i++)
        runUntil({&host, &second}, [] { return true; });
    CHECK(second.foundHostCount() == 0);
}

TEST(udp_link_keeps_games_apart)
{
    UdpLink host, client;
    CHECK(host.host("Other game", 4, freshGameId()));
    CHECK(client.search(freshGameId()));
    for (int i = 0; i < 40; i++)
        runUntil({&host, &client}, [] { return true; });
    CHECK(client.foundHostCount() == 0);
}

TEST(udp_link_tells_the_others_when_one_closes)
{
    const uint32_t game = freshGameId();
    UdpLink host, first, second;
    CHECK(host.host("Leaving", 4, game));
    CHECK(findAndJoin(host, first, game));
    CHECK(findAndJoin(host, second, game));
    first.close();
    CHECK(runUntil({&host, &second}, [&] { return host.connectedPlayers() == 0b101; }));
    CHECK(findAndJoin(host, first, game)); // the free number is given again
    CHECK(first.localPlayer() == 1);
    host.close();
    CHECK(runUntil({&first, &second}, [&] {
        return first.state() == UdpLink::State::Ended && second.state() == UdpLink::State::Ended;
    }));
}
