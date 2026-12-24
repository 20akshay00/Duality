// The lockstep layer of local wireless play (C3a, docs/console-plan.md): every console gets every
// player's input for a frame before it runs that frame, so all of them compute the same game.
//
// Player 0 hosts. Input read while running frame N is used on frame N + inputDelay. A client sends
// its inputs to the host; the host puts the players' inputs for a frame together and sends them to
// all. A frame runs only when it is complete, never on a timer: a late packet holds every console
// for a moment and never puts them out of step.
//
// Lost packets need no message of their own. A client repeats every input the host hasn't sent back
// in a complete frame, and the host repeats every complete frame that some client doesn't have yet.
// At most inputDelay frames are open at a time, so the packets stay small.
//
// It makes and reads packets but doesn't send them: the caller moves the bytes (dswifi on the DS,
// platform/pc/local_link on the PC). Once per display frame:
//
//     for each packet that arrived:  exchange.receive(fromPlayer, data, size);
//     if (const FrameInputs *inputs = exchange.beginFrame(localInput))
//     {
//         ... run the game's frame with *inputs ...
//         if (exchange.checksumDue())
//             exchange.reportChecksum(stateChecksum(root, Random::game()));
//         exchange.endFrame();
//     }
//     size = exchange.writePacket(buffer, sizeof buffer);   // the host's goes to every client
//     exchange.endTick();

#pragma once

#include <cstdint>

namespace lockstep {

constexpr int MAX_PLAYERS = 16; // dswifi's limit: a host and 15 clients
constexpr int MAX_INPUT_DELAY = 8;
// Checksums are compared on every 16th frame, the first included. More than MAX_INPUT_DELAY, so a
// client's checksum is repeated in several packets before the next replaces it.
constexpr int CHECKSUM_INTERVAL = 16;
constexpr uint32_t NO_FRAME = 0xffffffffu;

// Enough for either packet: one frame of 16 players from the host, or a client's MAX_INPUT_DELAY inputs.
constexpr int MIN_PACKET_CAPACITY = 128;

// What one player holds on one frame.
struct PlayerInput
{
    uint32_t actions = 0; // one bit per input action
    bool touching = false;
    uint8_t touchX = 0, touchY = 0; // bottom-screen pixels; 0 when not touching

    bool operator==(const PlayerInput &) const = default;
};

// Every player's input for one frame. A player who left holds nothing.
struct FrameInputs
{
    uint16_t present = 0; // bit p: player p is in the game on this frame, the same on every console
    PlayerInput players[MAX_PLAYERS];

    bool isPresent(int player) const { return present >> player & 1; }
};

enum class ExchangeState : uint8_t
{
    Running,
    OutOfStep, // two consoles' checksums differed: outOfStepFrame(), outOfStepPlayer()
    Dropped,   // the host went on without this console
    HostLost   // nothing from the host for silenceLimit ticks
};

struct ExchangeSettings
{
    int playerCount = 2;
    int localPlayer = 0; // 0 is the host
    int inputDelay = 3;  // frames, 1 to MAX_INPUT_DELAY; the same on every console
    int silenceLimit = 120; // ticks without a packet before a console counts as gone
};

class InputExchange
{
public:
    void start(const ExchangeSettings &settings);

    // This frame's inputs, or null while one is missing (or the exchange has stopped). `localInput`
    // is taken only when the frame runs. Each non-null result needs one endFrame().
    const FrameInputs *beginFrame(const PlayerInput &localInput);
    bool checksumDue() const { return frame_ % CHECKSUM_INTERVAL == 0; }
    void reportChecksum(uint32_t checksum); // the state after this frame ran, before endFrame()
    void endFrame();

    // Packets that are malformed, old or from a player who left are ignored.
    void receive(int fromPlayer, const uint8_t *data, int size);
    // The packet to send this tick; its size. `capacity` is at least MIN_PACKET_CAPACITY.
    int writePacket(uint8_t *out, int capacity) const;
    void endTick(); // counts the silence of the other consoles

    // On the host: the player's console is known to be gone (the link said so). Every console sees the
    // player leave on the same frame.
    void dropPlayer(int player);

    ExchangeState state() const { return state_; }
    uint32_t frame() const { return frame_; } // the next frame to run, or the one running
    uint32_t outOfStepFrame() const { return outOfStepFrame_; }
    int outOfStepPlayer() const { return outOfStepPlayer_; } // whose state differs from the host's

private:
    struct FrameChecksum
    {
        uint32_t frame = NO_FRAME;
        uint32_t checksum = 0;
    };

    // Frames in use reach from inputDelay before completeUntil_ to inputDelay after it.
    static constexpr uint32_t KEPT_FRAMES = 32;
    static constexpr int KEPT_CHECKSUMS = 4;
    static_assert(KEPT_FRAMES > 2 * MAX_INPUT_DELAY + 1);

    bool hosting() const { return settings_.localPlayer == 0; }
    FrameInputs &kept(uint32_t frame) { return frames_[frame % KEPT_FRAMES]; }
    const FrameInputs &kept(uint32_t frame) const { return frames_[frame % KEPT_FRAMES]; }
    bool hasLeft(int player) const { return left_ >> player & 1; }
    void completeFrames();
    void compareChecksum(int player);
    void receiveFromClient(int player, const uint8_t *data, int size);
    void receiveFromHost(const uint8_t *data, int size);
    int writeHostPacket(uint8_t *out, int capacity) const;
    int writeClientPacket(uint8_t *out) const;

    ExchangeSettings settings_;
    ExchangeState state_ = ExchangeState::Running;
    bool inFrame_ = false;
    uint32_t frame_ = 0;
    uint32_t completeUntil_ = 0; // every frame before this one has all its inputs

    FrameInputs frames_[KEPT_FRAMES];
    uint32_t inputUntil_[MAX_PLAYERS] = {}; // the player's inputs before this frame are here (a client: its own only)
    int silentTicks_[MAX_PLAYERS] = {};     // a client counts the host's only, at 0

    // The host's.
    uint16_t left_ = 0;
    uint32_t clientHasUntil_[MAX_PLAYERS] = {}; // each client's completeUntil_, as it last said
    FrameChecksum clientChecksums_[MAX_PLAYERS];

    FrameChecksum ownChecksums_[KEPT_CHECKSUMS];
    uint32_t lastChecksumFrame_ = NO_FRAME;
    uint32_t outOfStepFrame_ = NO_FRAME;
    int outOfStepPlayer_ = 0;
};

} // namespace lockstep
