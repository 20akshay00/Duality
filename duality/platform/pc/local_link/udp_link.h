// UdpLink: the PC's stand-in for the DS's local wireless (C3a, docs/console-plan.md). Games running
// on one PC find each other and exchange packets over UDP on 127.0.0.1, with dswifi's shape: one
// host, up to 15 clients, and packets only between the host and a client. Like the radio, it may
// lose packets; the layers above allow for that.
//
// A host takes the first free port of a short fixed range, and a search asks every port of it, so
// nothing needs an address. Only this PC can reach the ports: the system's firewall doesn't ask.
//
// Nothing waits: call update() once a frame, then receive() until it returns false. SDL-free (tested).

#pragma once

#include <cstdint>
#include <string>
#include <vector>

class UdpLink
{
public:
    static constexpr int MAX_PLAYERS = 16;       // the host and 15 clients
    static constexpr int MAX_PACKET_BYTES = 276; // dswifi's largest host packet
    static constexpr int MAX_NAME_BYTES = 31;

    enum class State : uint8_t
    {
        Closed,
        Hosting,
        Searching,
        Joining, // asked a host, no answer yet
        Joined,
        Refused, // the host is full or has closed its lobby
        Ended    // the host closed the link
    };

    struct FoundHost
    {
        uint16_t port = 0;
        std::string name;
        int players = 0, maxPlayers = 0; // the host counts as one
    };

    struct Packet
    {
        int fromPlayer = 0;
        int size = 0;
        uint8_t data[MAX_PACKET_BYTES];
    };

    UdpLink() = default;
    ~UdpLink() { close(); }
    UdpLink(const UdpLink &) = delete;
    UdpLink &operator=(const UdpLink &) = delete;

    // `gameId` keeps different games from finding each other. False if no port or socket is free.
    bool host(const std::string &name, int maxPlayers, uint32_t gameId);
    bool search(uint32_t gameId); // foundHosts() fills over the next frames
    bool join(const FoundHost &found); // while searching
    void close(); // tells the others

    void setJoiningAllowed(bool allowed) { joiningAllowed_ = allowed; } // the host's lobby is open (the default)

    void update(); // repeats a question that may have been lost
    bool receive(Packet &packet);
    // To a player: a client can send to the host (0) only. False if that player isn't connected.
    bool send(int toPlayer, const uint8_t *data, int size);

    State state() const { return state_; }
    int localPlayer() const { return localPlayer_; } // 0 for the host; a client's once it has joined
    // The host: bit p is set while player p is connected (its own bit too). A client knows only of the host and itself.
    uint16_t connectedPlayers() const { return connected_; }
    const std::vector<FoundHost> &foundHosts() const { return found_; }

private:
    bool open(uint16_t port); // 0: any free port
    void sendMessage(uint16_t toPort, uint8_t kind, uint8_t player, const uint8_t *payload, int size);
    bool handle(uint16_t fromPort, const uint8_t *message, int size, Packet &packet);
    void answerJoin(uint16_t fromPort);
    int playerAt(uint16_t port) const; // -1 if none

    intptr_t socket_ = -1;
    State state_ = State::Closed;
    uint32_t gameId_ = 0;
    std::string name_;
    int maxPlayers_ = 0;
    bool joiningAllowed_ = true;
    int localPlayer_ = 0;
    uint16_t connected_ = 0;
    uint16_t ports_[MAX_PLAYERS] = {}; // each connected player's; a client fills in the host's only
    std::vector<FoundHost> found_;
    int updatesUntilRepeat_ = 0;
};
