// Tests for nodes/lockstep/input_exchange.h (C3a step 3, docs/console-plan.md): several consoles in
// one process, each with its own tree, play one game over a link that delays, reorders and loses
// packets, and over the PC's UDP link. Every console must run the same frames with the same inputs.

#include "duality/core/random.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/lockstep/input_exchange.h"
#include "duality/nodes/lockstep/state_checksum.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/pc/local_link/udp_link.h"
#include "tests/check.h"

#include <chrono>
#include <cstring>
#include <memory>
#include <random>
#include <thread>
#include <utility>
#include <vector>

using namespace lockstep;

// One player's piece: action bits 0 and 1 walk, bit 2 rolls a die from Random::game(), the stylus
// moves it down.
class ExchangeWalker : public Node2D
{
    DL_NODE(ExchangeWalker, Node2D)

public:
    int rolled = 0;
    const PlayerInput *input = nullptr;

    void process() override
    {
        if (!input)
            return;
        position.x += fx12(int(input->actions & 1) - int(input->actions >> 1 & 1));
        if (input->actions & 4)
            rolled += Random::game().range(1, 7);
        if (input->touching)
            position.y += fx12(int(input->touchY)) / 64;
    }
};

DL_TYPE(ExchangeWalker, DL_FIELD(rolled));

namespace {

// What player `player` holds on its console's frame `frame`: made up, different for each.
PlayerInput playedInput(int player, uint32_t frame)
{
    PlayerInput input;
    const uint32_t beat = frame + uint32_t(player) * 13;
    input.actions = beat % 50 < 30 ? 1 : 2;
    if (beat % 37 < 3)
        input.actions |= 4;
    if (beat % 80 < 20)
    {
        input.touching = true;
        input.touchX = uint8_t(player * 10);
        input.touchY = uint8_t(beat % 192);
    }
    return input;
}

struct Console
{
    InputExchange exchange;
    SceneTree tree;
    Node2D root;
    ExchangeWalker walkers[MAX_PLAYERS];
    Random gameRandom{1234};
    int player = 0;
    bool on = true;

    // What each frame ran with, and the state after it.
    std::vector<FrameInputs> ran;
    std::vector<uint32_t> checksums;

    void start(int playerCount, int localPlayer, int inputDelay)
    {
        player = localPlayer;
        for (int i = 0; i < playerCount; i++)
            root.addChild(walkers[i]);
        tree.setRoot(root);
        ExchangeSettings settings;
        settings.playerCount = playerCount;
        settings.localPlayer = localPlayer;
        settings.inputDelay = inputDelay;
        settings.silenceLimit = 60;
        exchange.start(settings);
    }

    void runFrame()
    {
        const FrameInputs *inputs = exchange.beginFrame(playedInput(player, exchange.frame()));
        if (!inputs)
            return;
        for (int i = 0; i < MAX_PLAYERS; i++)
            walkers[i].input = inputs->isPresent(i) ? &inputs->players[i] : nullptr;
        std::swap(Random::game(), gameRandom);
        tree.process();
        tree.propagate();
        std::swap(Random::game(), gameRandom);
        ran.push_back(*inputs);
        checksums.push_back(stateChecksum(root, gameRandom));
        if (exchange.checksumDue())
            exchange.reportChecksum(checksums.back());
        exchange.endFrame();
    }
};

struct LinkQuality
{
    int lostPercent = 0;
    int mostExtraTicks = 0; // a packet takes 1 tick plus 0 to this many: later ones may overtake it
};

// Several consoles and the link between them, in one process.
class Session
{
public:
    Session(int playerCount, int inputDelay, LinkQuality quality = {}, int packetBytes = MIN_PACKET_CAPACITY)
        : quality_(quality), packetBytes_(packetBytes)
    {
        for (int player = 0; player < playerCount; player++)
        {
            consoles_.push_back(std::make_unique<Console>());
            consoles_.back()->start(playerCount, player, inputDelay);
        }
    }

    Console &operator[](int player) { return *consoles_[size_t(player)]; }

    void run(int ticks)
    {
        for (int i = 0; i < ticks; i++)
            tick();
    }

    // The first frame two consoles ran differently, of those both ran; -1 if none.
    int firstDifference()
    {
        const Console &host = *consoles_[0];
        for (auto &console : consoles_)
            for (size_t frame = 0; frame < std::min(host.checksums.size(), console->checksums.size()); frame++)
                if (console->checksums[frame] != host.checksums[frame] ||
                    console->ran[frame].present != host.ran[frame].present)
                    return int(frame);
        return -1;
    }

    size_t fewestFrames()
    {
        size_t fewest = SIZE_MAX;
        for (auto &console : consoles_)
            if (console->on)
                fewest = std::min(fewest, console->ran.size());
        return fewest;
    }

private:
    struct Flying
    {
        int arrives, from, to;
        std::vector<uint8_t> bytes;
    };

    void post(int from, int to, const uint8_t *data, int size)
    {
        if (link_.range(0, 100) < quality_.lostPercent)
            return;
        flying_.push_back({now_ + 1 + link_.range(0, quality_.mostExtraTicks + 1), from, to, {data, data + size}});
    }

    void tick()
    {
        now_++;
        std::vector<Flying> later;
        for (Flying &packet : flying_)
        {
            if (packet.arrives > now_)
                later.push_back(std::move(packet));
            else if (consoles_[size_t(packet.to)]->on)
                consoles_[size_t(packet.to)]->exchange.receive(packet.from, packet.bytes.data(), int(packet.bytes.size()));
        }
        flying_ = std::move(later);
        for (auto &console : consoles_)
        {
            if (!console->on)
                continue;
            console->runFrame();
            std::vector<uint8_t> packet(size_t(packetBytes_), 0);
            const int size = console->exchange.writePacket(packet.data(), packetBytes_);
            CHECK(size <= packetBytes_);
            if (console->player != 0)
                post(console->player, 0, packet.data(), size);
            else
                for (int player = 1; player < int(consoles_.size()); player++)
                    post(0, player, packet.data(), size);
            console->exchange.endTick();
        }
    }

    std::vector<std::unique_ptr<Console>> consoles_;
    LinkQuality quality_;
    int packetBytes_;
    std::vector<Flying> flying_;
    Random link_{99};
    int now_ = 0;
};

} // namespace

TEST(input_exchange_runs_every_frame_on_a_good_link)
{
    // One tick each way: a delay of 3 covers it, so no console ever waits.
    Session session(4, 3);
    session.run(600);
    for (int player = 0; player < 4; player++)
        CHECK(session[player].ran.size() == 600);
    CHECK(session.firstDifference() == -1);
    CHECK(session[0].walkers[3].rolled > 0);
}

TEST(input_exchange_gives_every_input_to_every_console_a_fixed_delay_later)
{
    Session session(3, 4, {20, 2});
    session.run(900);
    CHECK(session.fewestFrames() > 300);
    for (int player = 0; player < 3; player++)
        for (size_t frame = 0; frame < session[player].ran.size(); frame++)
            for (int from = 0; from < 3; from++)
            {
                const PlayerInput expected = frame < 4 ? PlayerInput() : playedInput(from, uint32_t(frame) - 4);
                if (!(session[player].ran[frame].players[from] == expected))
                {
                    CHECK(!"an input was lost, changed or late");
                    return;
                }
            }
}

TEST(input_exchange_stays_in_step_on_a_bad_link)
{
    for (const int players : {2, 4, 16}) // 16 in the smallest packets: one frame each
    {
        Session session(players, 3, {25, 2});
        session.run(1500);
        CHECK(session.fewestFrames() > 200);
        CHECK(session.firstDifference() == -1);
        for (int player = 0; player < players; player++)
            CHECK(session[player].exchange.state() == ExchangeState::Running);
    }
}

TEST(input_exchange_works_at_the_shortest_and_longest_delay)
{
    for (const int delay : {1, MAX_INPUT_DELAY})
    {
        Session session(4, delay, {10, 1});
        session.run(1000);
        CHECK(session.fewestFrames() > 200);
        CHECK(session.firstDifference() == -1);
    }
}

TEST(input_exchange_drops_a_silent_player_on_the_same_frame_everywhere)
{
    Session session(3, 3, {10, 1});
    session.run(200);
    session[2].on = false;
    session.run(400);
    CHECK(session.fewestFrames() > 300); // the game went on
    CHECK(session.firstDifference() == -1); // compares who was present on each frame too
    CHECK(session[0].ran.front().present == 0b111);
    CHECK(session[0].ran.back().present == 0b011);
    CHECK(session[0].ran.back().players[2] == PlayerInput());
    CHECK(session[1].ran.back().present == 0b011);

    // Its console comes back too late: it learns that the game went on without it.
    session[2].on = true;
    session.run(20);
    CHECK(session[2].exchange.state() == ExchangeState::Dropped);
}

TEST(input_exchange_drops_a_player_the_link_reports_gone_at_once)
{
    Session session(2, 3);
    session.run(100);
    session[1].on = false;
    session[0].exchange.dropPlayer(1);
    session.run(50);
    CHECK(session[0].ran.size() == 150); // no wait
    CHECK(session[0].ran.back().present == 0b01);
}

TEST(input_exchange_notices_a_lost_host)
{
    Session session(3, 3);
    session.run(100);
    session[0].on = false;
    session.run(70); // silenceLimit is 60
    CHECK(session[1].exchange.state() == ExchangeState::HostLost);
    CHECK(session[2].exchange.state() == ExchangeState::HostLost);
}

TEST(input_exchange_stops_every_console_when_one_is_out_of_step)
{
    Session session(3, 3, {10, 1});
    session.run(200);
    CHECK(session[2].exchange.state() == ExchangeState::Running);
    const uint32_t changedAt = session[2].exchange.frame();
    session[2].walkers[0].rolled++; // player 2's console computes something else from here
    session.run(100);
    const uint32_t nextChecked = (changedAt + CHECKSUM_INTERVAL - 1) / CHECKSUM_INTERVAL * CHECKSUM_INTERVAL;
    for (int player = 0; player < 3; player++)
    {
        CHECK(session[player].exchange.state() == ExchangeState::OutOfStep);
        CHECK(session[player].exchange.outOfStepFrame() == nextChecked);
        CHECK(session[player].exchange.outOfStepPlayer() == 2);
        CHECK(session[player].ran.size() < nextChecked + 40); // stopped soon after
    }
}

TEST(input_exchange_finds_a_difference_present_from_the_start)
{
    Session session(2, 3); // as an unmarked local view would be: differs on frame 0
    session[1].walkers[0].position.y = 5;
    session.run(20);
    CHECK(session[0].exchange.state() == ExchangeState::OutOfStep);
    CHECK(session[0].exchange.outOfStepFrame() == 0);
}

TEST(input_exchange_ignores_broken_packets)
{
    Session session(2, 3);
    session.run(50);
    Random noise{7};
    uint8_t bytes[MIN_PACKET_CAPACITY];
    for (int i = 0; i < 2000; i++)
    {
        const int size = noise.range(0, int(sizeof bytes) + 1);
        for (uint8_t &byte : bytes)
            byte = uint8_t(noise.next());
        session[0].exchange.receive(noise.range(-1, 18), bytes, size);
        session[1].exchange.receive(noise.range(1, 18), bytes, size); // not from the host: none count
    }
    // Real packets cut short, at every length.
    for (int player = 0; player < 2; player++)
    {
        uint8_t whole[MIN_PACKET_CAPACITY];
        const int size = session[player].exchange.writePacket(whole, sizeof whole);
        for (int cut = 0; cut < size; cut++)
            session[1 - player].exchange.receive(player, whole, cut);
    }
    session.run(50);
    CHECK(session.fewestFrames() == 100);
    CHECK(session.firstDifference() == -1);
}

TEST(input_exchange_plays_over_the_udp_link)
{
    const uint32_t game = std::random_device()();
    constexpr int PLAYERS = 3;
    UdpLink links[PLAYERS];
    Console consoles[PLAYERS];
    CHECK(links[0].host("Lockstep", PLAYERS, game));
    UdpLink::Packet packet;
    for (int player = 1; player < PLAYERS; player++)
    {
        CHECK(links[player].search(game));
        for (int i = 0; i < 2000 && links[player].state() != UdpLink::State::Joined; i++)
        {
            links[player].update();
            links[0].receive(packet);
            links[player].receive(packet);
            if (links[player].state() == UdpLink::State::Searching && !links[player].foundHosts().empty())
                links[player].join(links[player].foundHosts()[0]);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(links[player].state() == UdpLink::State::Joined);
    }
    for (int i = 0; i < PLAYERS; i++)
        consoles[i].start(PLAYERS, links[i].localPlayer(), 3);

    for (int tick = 0; tick < 5000 && consoles[PLAYERS - 1].ran.size() < 300; tick++)
    {
        for (int i = 0; i < PLAYERS; i++)
        {
            while (links[i].receive(packet))
                consoles[i].exchange.receive(packet.fromPlayer, packet.data, packet.size);
            consoles[i].runFrame();
            uint8_t out[UdpLink::MAX_PACKET_BYTES];
            const int size = consoles[i].exchange.writePacket(out, sizeof out);
            for (int to = 0; to < PLAYERS; to++)
                if (to != i)
                    links[i].send(to, out, size); // refused between clients
        }
        if (tick % 16 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    for (int i = 0; i < PLAYERS; i++)
    {
        CHECK(consoles[i].ran.size() >= 290);
        CHECK(consoles[i].exchange.state() == ExchangeState::Running);
        for (size_t frame = 0; frame < std::min(consoles[0].ran.size(), consoles[i].ran.size()); frame++)
            if (consoles[i].checksums[frame] != consoles[0].checksums[frame])
            {
                CHECK(!"a console ran a frame differently");
                break;
            }
    }
}
