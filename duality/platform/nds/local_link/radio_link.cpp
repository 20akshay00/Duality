#include "duality/platform/nds/local_link/radio_link.h"

#include "duality/core/debug.h"
#include "duality/platform/nds/vblank_wait.h"

#include <nds.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

// On the air, each packet starts with a mark and its size: a packet cut short, padded or another
// program's is then ignored.
constexpr uint8_t MARK = 0xD5;
constexpr int HEADER_BYTES = 2;
constexpr int AIR_BYTES = HEADER_BYTES + LocalLink::MAX_PACKET_BYTES;

constexpr int CHANNEL = 6;
constexpr int READ_HOSTS_UPDATES = 15;
constexpr int JOIN_UPDATES = 600; // no answer for this long: refused
constexpr int GOODBYE_VBLANKS = 3; // for the others to hear that this console leaves

// Packets on their way from dswifi's handlers to receive(). A handler may only copy: it runs inside
// dswifi. When the ring is full the newest is lost, as on the air. 15 clients send at most a REPLY and a
// message each per frame.
constexpr uint32_t RING_PACKETS = 32;
struct AirPacket
{
    int fromPlayer;
    uint8_t bytes[(AIR_BYTES + 3) & ~3];
};
AirPacket ring[RING_PACKETS];
volatile uint32_t written = 0, taken = 0; // counts; wrapping is fine

void keepPacket(int fromPlayer, int address, int length)
{
    if (length < HEADER_BYTES || written - taken == RING_PACKETS)
        return;
    AirPacket &packet = ring[written % RING_PACKETS];
    packet.fromPlayer = fromPlayer;
    Wifi_RxRawReadPacket(address, std::min(length, AIR_BYTES), packet.bytes);
    if (packet.bytes[0] != MARK || packet.bytes[1] > std::min(length, AIR_BYTES) - HEADER_BYTES)
        return;
    asm volatile("" ::: "memory"); // the packet is whole before it counts as written
    written = written + 1;
}

void packetFromClient(Wifi_MPPacketType, int aid, int address, int length)
{
    if (aid > 0 && aid < LocalLink::MAX_PLAYERS)
        keepPacket(aid, address, length);
}

void packetFromHost(Wifi_MPPacketType, int address, int length) { keepPacket(0, address, length); }

int onAir(uint8_t (&out)[AIR_BYTES], const uint8_t *data, int size)
{
    out[0] = MARK;
    out[1] = uint8_t(size);
    std::memcpy(out + HEADER_BYTES, data, size_t(size));
    return HEADER_BYTES + size;
}

void yieldUntilVBlank() { cothread_yield_irq(IRQ_VBLANK); }

void waitVBlanks(int count)
{
    for (int i = 0; i < count; i++)
        yieldUntilVBlank();
}

// Once started, dswifi and the radio stay on until the console is switched off. With 0.4.2 (in melonDS)
// neither way back works: after Wifi_DisableWifi the radio never comes on again, though dswifi says it is
// ready, and after Wifi_Deinit a second Wifi_InitDefault never returns.
bool startRadio()
{
#if defined(DL_LINK)
    debug::log("local play: not in a debug build, whose radio is the PC link's");
    return false;
#else
    static bool started = false;
    if (!started)
        started = Wifi_InitDefault(WIFI_LOCAL_ONLY | WIFI_DS_MODE_ONLY | WIFI_ENABLE_LED);
    if (!started)
    {
        debug::log("local play: dswifi didn't start");
        return false;
    }
    platform::waitForVBlank = yieldUntilVBlank; // from now on: dswifi's thread keeps running
    return true;
#endif
}

// Between sessions: a client that looks for nobody. Leaving host mode stops the beacon.
void idleRadio()
{
    Wifi_MultiplayerClientMode(size_t(AIR_BYTES));
    Wifi_EnableWifi(); // on, but neither scanning nor connected
}

// A host on the DS is known by the end of its address; two alike among a room's hosts is unlikely.
uint16_t shortAddress(const Wifi_AccessPoint &ap) { return uint16_t(ap.bssid[4] << 8 | ap.bssid[5]); }

} // namespace

LocalLink &consoleLocalLink()
{
    static RadioLink link;
    return link;
}

bool RadioLink::host(const char *name, int maxPlayers, uint32_t gameId)
{
    close();
    if (!startRadio() ||
        Wifi_MultiplayerHostMode(std::clamp(maxPlayers, 2, MAX_PLAYERS) - 1, size_t(AIR_BYTES), size_t(AIR_BYTES)) != 0)
        return false;
    state_ = State::Hosting;
    gameId_ = gameId;
    std::snprintf(name_, sizeof name_, "%s", name);
    connected_ = 1;
    return true;
}

bool RadioLink::search(uint32_t gameId)
{
    close();
    if (!startRadio() || Wifi_MultiplayerClientMode(size_t(AIR_BYTES)) != 0)
        return false;
    state_ = State::Searching;
    gameId_ = gameId;
    return true;
}

bool RadioLink::join(const FoundHost &found)
{
    if (state_ != State::Searching && state_ != State::Refused)
        return false;
    for (int i = 0; i < foundCount_; i++)
        if (found_[i].address == found.address)
        {
            Wifi_AccessPoint ap = accessPoints_[i];
            if (Wifi_ConnectOpenAP(&ap) != 0)
                return false;
            state_ = State::Joining;
            updates_ = 0;
            return true;
        }
    return false;
}

void RadioLink::close()
{
    if (state_ != State::Closed)
    {
        if (state_ == State::Hosting)
        {
            for (int player = 1; player < MAX_PLAYERS; player++)
                if (connected_ >> player & 1)
                    Wifi_MultiplayerKickClientByAID(player);
        }
        else if (state_ == State::Joined || state_ == State::Joining)
            Wifi_DisconnectAP();
        if (connected_ & ~1u || state_ == State::Joined || state_ == State::Joining)
            waitVBlanks(GOODBYE_VBLANKS);
        idleRadio();
    }
    state_ = State::Closed;
    modeReady_ = false;
    joiningAllowed_ = true;
    connected_ = 0;
    foundCount_ = 0;
    updates_ = 0;
    taken = written;
}

void RadioLink::setJoiningAllowed(bool allowed)
{
    joiningAllowed_ = allowed;
    if (state_ == State::Hosting && modeReady_)
        Wifi_MultiplayerAllowNewClients(allowed);
}

void RadioLink::disconnect(int player)
{
    if (state_ != State::Hosting || player <= 0 || player >= MAX_PLAYERS || !(connected_ >> player & 1))
        return;
    Wifi_MultiplayerKickClientByAID(player);
    connected_ &= uint16_t(~(1u << player));
}

void RadioLink::startHosting()
{
    Wifi_MultiplayerFromClientSetPacketHandler(packetFromClient);
    Wifi_SetChannel(CHANNEL);
    Wifi_MultiplayerAllowNewClients(joiningAllowed_);
    // The beacon's name is UTF-16, ten characters: a player's name, which the engine keeps in Latin-1.
    constexpr int NAME_CHARACTERS = DSWIFI_BEACON_NAME_SIZE / 2;
    uint16_t name[NAME_CHARACTERS] = {};
    int length = 0;
    for (; length < NAME_CHARACTERS && name_[length]; length++)
        name[length] = uint8_t(name_[length]);
    Wifi_MultiplayerHostName(name, uint8_t(length));
    if (Wifi_BeaconStart("duality", gameId_) != 0)
        debug::log("local play: the beacon didn't start");
}

void RadioLink::startScanning()
{
    Wifi_MultiplayerFromHostSetPacketHandler(packetFromHost);
    Wifi_ScanModeFilter(WSCAN_LIST_NDS_HOSTS);
    Wifi_ScanMode();
}

void RadioLink::readFoundHosts()
{
    foundCount_ = 0;
    const int count = Wifi_GetNumAP();
    for (int i = 0; i < count && foundCount_ < MAX_FOUND_HOSTS; i++)
    {
        Wifi_AccessPoint &ap = accessPoints_[foundCount_];
        if (Wifi_GetAPData(i, &ap) != WIFI_RETURN_OK || !(ap.flags & WFLAG_APDATA_NINTENDO_TAG) ||
            ap.nintendo.game_id != gameId_ || !ap.nintendo.allows_connections)
            continue;
        FoundHost &host = found_[foundCount_++];
        host.address = shortAddress(ap);
        host.players = ap.nintendo.players_current;
        host.maxPlayers = ap.nintendo.players_max;
        const int length = std::min(int(ap.nintendo.name_len), DSWIFI_BEACON_NAME_SIZE / 2);
        for (int c = 0; c < length; c++)
            host.name[c] = ap.nintendo.name[c] < 256 ? char(ap.nintendo.name[c]) : '?';
        host.name[length] = 0;
    }
}

void RadioLink::update()
{
    if (state_ == State::Closed)
        return;
    if (!modeReady_)
    {
        if (!Wifi_LibraryModeReady())
            return;
        modeReady_ = true;
        state_ == State::Hosting ? startHosting() : startScanning();
        return;
    }
    switch (state_)
    {
    case State::Hosting:
        connected_ = uint16_t(Wifi_MultiplayerGetClientMask() | 1);
        break;
    case State::Searching:
        if (updates_++ % READ_HOSTS_UPDATES == 0)
            readFoundHosts();
        break;
    case State::Joining:
        if (const int status = Wifi_AssocStatus(); status == ASSOCSTATUS_ASSOCIATED)
        {
            state_ = State::Joined;
            connected_ = 1;
        }
        else if (status == ASSOCSTATUS_CANNOTCONNECT || ++updates_ > JOIN_UPDATES)
            state_ = State::Refused;
        break;
    case State::Joined:
        if (Wifi_AssocStatus() != ASSOCSTATUS_ASSOCIATED)
        {
            state_ = State::Ended;
            connected_ = 0;
        }
        break;
    default:
        break;
    }
}

bool RadioLink::receive(Packet &packet)
{
    if (taken == written)
        return false;
    const AirPacket &air = ring[taken % RING_PACKETS];
    packet.fromPlayer = air.fromPlayer;
    packet.size = air.bytes[1];
    std::memcpy(packet.data, air.bytes + HEADER_BYTES, size_t(packet.size));
    asm volatile("" ::: "memory"); // copied before its place is free again
    taken = taken + 1;
    return true;
}

bool RadioLink::sendFrame(const uint8_t *data, int size)
{
    if ((state_ != State::Hosting && state_ != State::Joined) || !modeReady_ || size < 0 || size > MAX_PACKET_BYTES)
        return false;
    uint8_t air[AIR_BYTES];
    const int bytes = onAir(air, data, size);
    return (state_ == State::Hosting ? Wifi_MultiplayerHostCmdTxFrame(air, size_t(bytes))
                                     : Wifi_MultiplayerClientReplyTxFrame(air, size_t(bytes))) == 0;
}

bool RadioLink::sendMessage(int toPlayer, const uint8_t *data, int size)
{
    const bool reachable = state_ == State::Hosting ? toPlayer > 0 && toPlayer < MAX_PLAYERS
                                                    : state_ == State::Joined && toPlayer == 0;
    if (!reachable || !(connected_ >> toPlayer & 1) || size < 0 || size > MAX_PACKET_BYTES)
        return false;
    uint8_t air[AIR_BYTES];
    const int bytes = onAir(air, data, size);
    return (state_ == State::Hosting ? Wifi_MultiplayerHostToClientDataTxFrame(toPlayer, air, size_t(bytes))
                                     : Wifi_MultiplayerClientToHostDataTxFrame(air, size_t(bytes))) == 0;
}
