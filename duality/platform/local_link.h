// LocalLink: consoles near each other, with no access point between them (C3a, docs/console-plan.md).
// The shape is dswifi's local multiplayer mode: one host, up to 15 clients, and packets only between
// the host and a client. A packet may be lost, arrive late or overtake another; the layers above
// (nodes/lockstep) allow for that.
//
// Two ways to send, because the radio has two. A frame's packet is its fast exchange: one packet from
// the host reaches every client, and each client's own goes back as the answer to it. A message goes
// to one player, for what isn't the same for all or isn't sent every frame.
//
// The back ends: platform/pc/local_link/udp_link.h, games on one PC, which the PC host always has; and
// the DS's radio, platform/nds/local_link/radio_link.h, only in games with a LocalSession in a scene.
//
// Nothing waits: call update() once per display frame, then receive() until it returns false.

#pragma once

#include <cstdint>

class LocalLink
{
public:
    static constexpr int MAX_PLAYERS = 16;       // the host and 15 clients
    // Of either kind. dswifi takes 276 from the host and 227 from a client, but in melonDS those arrived
    // damaged and 128 didn't (hardware_probes/local_wireless).
    static constexpr int MAX_PACKET_BYTES = 128;
    static constexpr int MAX_NAME_BYTES = 31;
    static constexpr int MAX_FOUND_HOSTS = 16;

    enum class State : uint8_t
    {
        Closed,
        Hosting,
        Searching,
        Joining, // asked a host, no answer yet
        Joined,
        Refused, // the host is full or has closed its lobby
        Ended    // the host closed the link, or sent this console away
    };

    struct FoundHost
    {
        uint16_t address = 0; // the back end's own
        uint8_t players = 0, maxPlayers = 0; // the host counts as one
        char name[MAX_NAME_BYTES + 1] = "";
    };

    struct Packet
    {
        int fromPlayer = 0;
        int size = 0;
        uint8_t data[MAX_PACKET_BYTES];
    };

    virtual ~LocalLink() = default;

    // `gameId` keeps different games from finding each other. False if the link can't start.
    virtual bool host(const char *name, int maxPlayers, uint32_t gameId) = 0;
    virtual bool search(uint32_t gameId) = 0; // foundHost() fills over the next frames
    virtual bool join(const FoundHost &found) = 0; // while searching, or after a refusal
    virtual void close() = 0; // tells the others

    // The host's: whether its lobby is open (it is at first), and sending one client away.
    virtual void setJoiningAllowed(bool allowed) = 0;
    virtual void disconnect(int player) = 0;

    virtual void update() = 0;
    virtual bool receive(Packet &packet) = 0;
    // Once per display frame: the host's goes to every client, a client's to the host. One that hasn't
    // gone out yet may be replaced by the next. False if the link isn't connected.
    virtual bool sendFrame(const uint8_t *data, int size) = 0;
    // To a player: a client can send to the host (0) only. False if that player isn't connected.
    virtual bool sendMessage(int toPlayer, const uint8_t *data, int size) = 0;

    virtual State state() const = 0;
    // 0 for the host; a client's once it has joined, or -1 where the back end can't tell (the DS's radio).
    virtual int localPlayer() const = 0;
    // The host: bit p is set while player p is connected (its own bit too). A client knows of the
    // host, and of itself if localPlayer() does.
    virtual uint16_t connectedPlayers() const = 0;
    // The hosts that answered lately, in no fixed order.
    virtual int foundHostCount() const = 0;
    virtual const FoundHost &foundHost(int index) const = 0;
};

// The DS's radio (platform/nds). Naming it links dswifi: only the generated scenes.cpp does.
LocalLink &consoleLocalLink();
