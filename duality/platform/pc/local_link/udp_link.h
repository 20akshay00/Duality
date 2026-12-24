// UdpLink: the PC's stand-in for the DS's local wireless (platform/local_link.h). Games running on one
// PC find each other and exchange packets over UDP on 127.0.0.1.
//
// A host takes the first free port of a short fixed range, and a search asks every port of it, so
// nothing needs an address. Only this PC can reach the ports: the system's firewall doesn't ask.
// SDL-free (tested).

#pragma once

#include "duality/platform/local_link.h"

#include <cstdint>

class UdpLink : public LocalLink
{
public:
    UdpLink() = default;
    ~UdpLink() override { close(); }
    UdpLink(const UdpLink &) = delete;
    UdpLink &operator=(const UdpLink &) = delete;

    // Whether any link of this program is open: a replay then keeps the DS's speed, since the other
    // console's program runs beside it.
    static bool anyOpen();

    bool host(const char *name, int maxPlayers, uint32_t gameId) override;
    bool search(uint32_t gameId) override;
    bool join(const FoundHost &found) override;
    void close() override;
    void setJoiningAllowed(bool allowed) override { joiningAllowed_ = allowed; }
    void disconnect(int player) override;
    void update() override; // repeats a question that may have been lost
    bool receive(Packet &packet) override;
    bool sendFrame(const uint8_t *data, int size) override;
    bool sendMessage(int toPlayer, const uint8_t *data, int size) override;

    State state() const override { return state_; }
    int localPlayer() const override { return localPlayer_; }
    uint16_t connectedPlayers() const override { return connected_; }
    int foundHostCount() const override { return foundCount_; }
    const FoundHost &foundHost(int index) const override { return found_[index]; }

private:
    bool open(uint16_t port); // 0: any free port
    void sendDatagram(uint16_t toPort, uint8_t kind, uint8_t player, const uint8_t *payload, int size);
    bool handle(uint16_t fromPort, const uint8_t *message, int size, Packet &packet);
    void answerJoin(uint16_t fromPort);
    void addFound(uint16_t port, const uint8_t *payload, int size);
    void forgetSilentHosts();
    int playerAt(uint16_t port) const; // -1 if none

    intptr_t socket_ = -1;
    State state_ = State::Closed;
    uint32_t gameId_ = 0;
    char name_[MAX_NAME_BYTES + 1] = "";
    int maxPlayers_ = 0;
    bool joiningAllowed_ = true;
    int localPlayer_ = 0;
    uint16_t connected_ = 0;
    uint16_t ports_[MAX_PLAYERS] = {}; // each connected player's; a client fills in the host's only
    FoundHost found_[MAX_FOUND_HOSTS];
    int foundSilence_[MAX_FOUND_HOSTS] = {}; // updates since it last answered
    int foundCount_ = 0;
    int updatesUntilRepeat_ = 0;
};
