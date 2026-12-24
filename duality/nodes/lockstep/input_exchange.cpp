#include "duality/nodes/lockstep/input_exchange.h"

#include "duality/core/assert.h"

namespace lockstep {

namespace {

// The packets, little-endian:
//   host    kind, frame count, out-of-step player, 0, first frame (4), out-of-step frame (4),
//           then per frame: present (2) and an input for each present player
//   client  kind, input count, 0, 0, first frame (4), checksum's frame (4), checksum (4), inputs
// A client's first frame is also its acknowledgement: it has every complete frame before it.
constexpr uint8_t HOST_PACKET = 'H';
constexpr uint8_t CLIENT_PACKET = 'C';
constexpr int HOST_HEADER_BYTES = 12;
constexpr int CLIENT_HEADER_BYTES = 16;
constexpr int INPUT_BYTES = 6; // actions (4), touch x, touch y
constexpr int PRESENT_BYTES = 2;
constexpr uint8_t NOT_TOUCHING = 0xff; // as y: the screen ends at 191

static_assert(HOST_HEADER_BYTES + PRESENT_BYTES + MAX_PLAYERS * INPUT_BYTES <= MIN_PACKET_CAPACITY);
static_assert(CLIENT_HEADER_BYTES + MAX_INPUT_DELAY * INPUT_BYTES <= MIN_PACKET_CAPACITY);
static_assert(CHECKSUM_INTERVAL > MAX_INPUT_DELAY);

// Byte by byte: a packet's fields needn't be aligned, which the ARM9 requires of a 32-bit access.
void put32(uint8_t *out, uint32_t value)
{
    for (int i = 0; i < 4; i++)
        out[i] = uint8_t(value >> (8 * i));
}

uint32_t get32(const uint8_t *in)
{
    return uint32_t(in[0]) | uint32_t(in[1]) << 8 | uint32_t(in[2]) << 16 | uint32_t(in[3]) << 24;
}

void putInput(uint8_t *out, const PlayerInput &input)
{
    put32(out, input.actions);
    out[4] = input.touching ? input.touchX : 0;
    out[5] = input.touching ? input.touchY : NOT_TOUCHING;
}

PlayerInput getInput(const uint8_t *in)
{
    PlayerInput input;
    input.actions = get32(in);
    input.touching = in[5] != NOT_TOUCHING;
    if (input.touching)
    {
        input.touchX = in[4];
        input.touchY = in[5];
    }
    return input;
}

} // namespace

void InputExchange::start(const ExchangeSettings &settings)
{
    DL_ASSERT(settings.playerCount >= 1 && settings.playerCount <= MAX_PLAYERS, "lockstep: %d players (1 to %d)",
              settings.playerCount, MAX_PLAYERS);
    DL_ASSERT(settings.localPlayer >= 0 && settings.localPlayer < settings.playerCount,
              "lockstep: player %d of %d", settings.localPlayer, settings.playerCount);
    // Without a delay a frame would need its input before the frame that reads it.
    DL_ASSERT(settings.inputDelay >= 1 && settings.inputDelay <= MAX_INPUT_DELAY,
              "lockstep: an input delay of %d frames (1 to %d)", settings.inputDelay, MAX_INPUT_DELAY);
    *this = InputExchange();
    settings_ = settings;
    // Nobody has input for the first frames: they are complete, and hold nothing.
    completeUntil_ = uint32_t(settings.inputDelay);
    for (uint32_t frame = 0; frame < completeUntil_; frame++)
        kept(frame).present = uint16_t((1u << settings.playerCount) - 1);
    for (int player = 0; player < settings.playerCount; player++)
        inputUntil_[player] = clientHasUntil_[player] = completeUntil_;
}

const FrameInputs *InputExchange::beginFrame(const PlayerInput &localInput)
{
    DL_ASSERT(!inFrame_, "lockstep: beginFrame twice without endFrame");
    if (!frameReady())
        return nullptr;
    inFrame_ = true;
    const int local = settings_.localPlayer;
    PlayerInput &slot = kept(inputUntil_[local]).players[local];
    slot = localInput;
    if (!slot.touching) // as the other consoles will read it
        slot.touchX = slot.touchY = 0;
    inputUntil_[local]++;
    if (hosting())
        completeFrames();
    return &kept(frame_);
}

void InputExchange::endFrame()
{
    DL_ASSERT(inFrame_, "lockstep: endFrame without beginFrame");
    inFrame_ = false;
    frame_++;
}

void InputExchange::reportChecksum(uint32_t checksum)
{
    DL_ASSERT(inFrame_ && checksumDue(), "lockstep: no checksum is due on frame %u", unsigned(frame_));
    ownChecksums_[frame_ / CHECKSUM_INTERVAL % KEPT_CHECKSUMS] = {frame_, checksum};
    lastChecksumFrame_ = frame_;
    if (hosting())
        for (int player = 1; player < settings_.playerCount; player++)
            compareChecksum(player); // a client may have run this frame first
}

// On the host: moves completeUntil_ past every frame that has all its inputs.
void InputExchange::completeFrames()
{
    while (true) // ends at the host's own input: it never leaves
    {
        uint16_t present = 0;
        for (int player = 0; player < settings_.playerCount; player++)
        {
            if (inputUntil_[player] > completeUntil_)
                present |= uint16_t(1u << player);
            else if (!hasLeft(player))
                return;
        }
        FrameInputs &inputs = kept(completeUntil_);
        inputs.present = present;
        for (int player = 0; player < settings_.playerCount; player++)
            if (!inputs.isPresent(player))
                inputs.players[player] = {};
        completeUntil_++;
    }
}

void InputExchange::compareChecksum(int player)
{
    const FrameChecksum &theirs = clientChecksums_[player];
    if (state_ != ExchangeState::Running || hasLeft(player) || theirs.frame == NO_FRAME)
        return;
    const FrameChecksum &own = ownChecksums_[theirs.frame / CHECKSUM_INTERVAL % KEPT_CHECKSUMS];
    if (own.frame != theirs.frame || own.checksum == theirs.checksum)
        return;
    state_ = ExchangeState::OutOfStep;
    outOfStepFrame_ = theirs.frame;
    outOfStepPlayer_ = player;
}

void InputExchange::receive(int fromPlayer, const uint8_t *data, int size)
{
    if (hosting() && fromPlayer > 0 && fromPlayer < settings_.playerCount)
        receiveFromClient(fromPlayer, data, size);
    else if (!hosting() && fromPlayer == 0)
        receiveFromHost(data, size);
}

void InputExchange::receiveFromClient(int player, const uint8_t *data, int size)
{
    if (size < CLIENT_HEADER_BYTES || data[0] != CLIENT_PACKET || hasLeft(player))
        return;
    const int count = data[1];
    const uint32_t first = get32(data + 4);
    // A client can't have a frame the host hasn't completed, nor input further ahead than the delay.
    if (size != CLIENT_HEADER_BYTES + count * INPUT_BYTES || count > settings_.inputDelay || first > completeUntil_)
        return;
    silentTicks_[player] = 0;
    heard_ |= uint16_t(1u << player);
    if (first > clientHasUntil_[player]) // packets may arrive out of order
        clientHasUntil_[player] = first;
    for (int i = 0; i < count; i++)
    {
        const uint32_t frame = first + uint32_t(i);
        if (frame != inputUntil_[player])
            continue; // here already
        kept(frame).players[player] = getInput(data + CLIENT_HEADER_BYTES + i * INPUT_BYTES);
        inputUntil_[player]++;
    }
    completeFrames();

    const FrameChecksum checksum{get32(data + 8), get32(data + 12)};
    const FrameChecksum &last = clientChecksums_[player];
    if (checksum.frame != NO_FRAME && (last.frame == NO_FRAME || checksum.frame > last.frame))
    {
        clientChecksums_[player] = checksum;
        compareChecksum(player);
    }
}

void InputExchange::receiveFromHost(const uint8_t *data, int size)
{
    if (size < HOST_HEADER_BYTES || data[0] != HOST_PACKET || state_ != ExchangeState::Running)
        return;
    silentTicks_[0] = 0;
    heard_ |= 1;
    if (const uint32_t frame = get32(data + 8); frame != NO_FRAME)
    {
        state_ = ExchangeState::OutOfStep;
        outOfStepFrame_ = frame;
        outOfStepPlayer_ = data[2];
        return;
    }
    const uint32_t first = get32(data + 4);
    if (first > completeUntil_) // the host no longer repeats what this console lacks
    {
        state_ = ExchangeState::Dropped;
        return;
    }
    const uint8_t *at = data + HOST_HEADER_BYTES;
    const uint8_t *const end = data + size;
    for (int i = 0; i < data[1]; i++)
    {
        if (end - at < PRESENT_BYTES)
            return;
        FrameInputs inputs;
        inputs.present = uint16_t(at[0] | at[1] << 8);
        at += PRESENT_BYTES;
        for (int player = 0; player < MAX_PLAYERS; player++)
        {
            if (!inputs.isPresent(player))
                continue;
            if (end - at < INPUT_BYTES)
                return;
            inputs.players[player] = getInput(at);
            at += INPUT_BYTES;
        }
        if (first + uint32_t(i) != completeUntil_)
            continue; // here already
        if (!inputs.isPresent(settings_.localPlayer))
        {
            state_ = ExchangeState::Dropped;
            return;
        }
        if (completeUntil_ == inputUntil_[settings_.localPlayer])
            return; // a frame can't be complete without this console's own input
        kept(completeUntil_) = inputs;
        completeUntil_++;
    }
}

int InputExchange::writePacket(uint8_t *out, int capacity) const
{
    DL_ASSERT(capacity >= MIN_PACKET_CAPACITY, "lockstep: packets of %d bytes (at least %d)", capacity,
              MIN_PACKET_CAPACITY);
    return hosting() ? writeHostPacket(out, capacity) : writeClientPacket(out);
}

int InputExchange::writeHostPacket(uint8_t *out, int capacity) const
{
    // From the oldest frame a client still lacks, as many as fit; the rest follow once it has these.
    uint32_t first = completeUntil_;
    for (int player = 1; player < settings_.playerCount; player++)
        if (!hasLeft(player) && clientHasUntil_[player] < first)
            first = clientHasUntil_[player];
    int size = HOST_HEADER_BYTES;
    int count = 0;
    for (uint32_t frame = first; frame < completeUntil_; frame++)
    {
        const FrameInputs &inputs = kept(frame);
        const int bytes = PRESENT_BYTES + __builtin_popcount(inputs.present) * INPUT_BYTES;
        if (size + bytes > capacity)
            break;
        out[size] = uint8_t(inputs.present);
        out[size + 1] = uint8_t(inputs.present >> 8);
        size += PRESENT_BYTES;
        for (int player = 0; player < settings_.playerCount; player++)
        {
            if (!inputs.isPresent(player))
                continue;
            putInput(out + size, inputs.players[player]);
            size += INPUT_BYTES;
        }
        count++;
    }
    out[0] = HOST_PACKET;
    out[1] = uint8_t(count);
    out[2] = uint8_t(outOfStepPlayer_);
    out[3] = 0;
    put32(out + 4, first);
    put32(out + 8, outOfStepFrame_);
    return size;
}

int InputExchange::writeClientPacket(uint8_t *out) const
{
    const int local = settings_.localPlayer;
    const uint32_t count = inputUntil_[local] - completeUntil_;
    out[0] = CLIENT_PACKET;
    out[1] = uint8_t(count);
    out[2] = out[3] = 0;
    put32(out + 4, completeUntil_);
    put32(out + 8, lastChecksumFrame_);
    put32(out + 12, lastChecksumFrame_ == NO_FRAME
                        ? 0
                        : ownChecksums_[lastChecksumFrame_ / CHECKSUM_INTERVAL % KEPT_CHECKSUMS].checksum);
    for (uint32_t i = 0; i < count; i++)
        putInput(out + CLIENT_HEADER_BYTES + i * INPUT_BYTES, kept(completeUntil_ + i).players[local]);
    return CLIENT_HEADER_BYTES + int(count) * INPUT_BYTES;
}

void InputExchange::endTick()
{
    if (state_ != ExchangeState::Running)
        return;
    if (!hosting())
    {
        if (++silentTicks_[0] > silenceAllowed(0))
            state_ = ExchangeState::HostLost;
        return;
    }
    for (int player = 1; player < settings_.playerCount; player++)
        if (!hasLeft(player) && ++silentTicks_[player] > silenceAllowed(player))
            dropPlayer(player);
}

void InputExchange::dropPlayer(int player)
{
    DL_ASSERT(hosting() && player > 0 && player < settings_.playerCount, "lockstep: can't drop player %d", player);
    left_ |= uint16_t(1u << player);
    completeFrames(); // the frames that waited for it
}

} // namespace lockstep
