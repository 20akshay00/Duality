// RadioLink: local wireless between consoles (platform/local_link.h) over the DS's radio, with dswifi's
// local multiplayer mode. A frame's packet is a CMD from the host and a REPLY from each client; a
// message is a plain data packet. A client's player number on the link is its association ID.
//
// Nothing waits for the radio: host(), search() and join() return at once, and update() goes on when
// dswifi's mode change is done, some frames later. Two exceptions, each a few frames long: the first
// session of a run starts dswifi, and close() gives the goodbye time to leave.
//
// dswifi takes about 45 KB of heap when the first session starts, and keeps it and the radio on, idle
// between sessions, until the console is switched off (radio_link.cpp, startRadio, says why). If it
// can't start, host() and search() return false. A DSi plays in DS mode. Debug builds use the radio for the PC link
// (dsi_link/debug_link.h), and the two can't run together: there, host() and search() return false.

#pragma once

#include "duality/platform/local_link.h"

#include <dswifi9.h>

#include <cstdint>

class RadioLink : public LocalLink
{
public:
    bool host(const char *name, int maxPlayers, uint32_t gameId) override;
    bool search(uint32_t gameId) override;
    bool join(const FoundHost &found) override;
    void close() override;
    void setJoiningAllowed(bool allowed) override;
    void disconnect(int player) override;
    void update() override;
    bool receive(Packet &packet) override;
    bool sendFrame(const uint8_t *data, int size) override;
    bool sendMessage(int toPlayer, const uint8_t *data, int size) override;

    State state() const override { return state_; }
    int localPlayer() const override { return state_ == State::Joined ? -1 : 0; } // dswifi doesn't tell a client
    uint16_t connectedPlayers() const override { return connected_; }
    int foundHostCount() const override { return foundCount_; }
    const FoundHost &foundHost(int index) const override { return found_[index]; }

private:
    void startHosting();
    void startScanning();
    void readFoundHosts();

    State state_ = State::Closed;
    bool modeReady_ = false; // dswifi has changed to the mode host() or search() asked for
    uint32_t gameId_ = 0;
    char name_[MAX_NAME_BYTES + 1] = "";
    bool joiningAllowed_ = true;
    uint16_t connected_ = 0;
    int updates_ = 0; // since the last read of the found hosts, or since join()
    FoundHost found_[MAX_FOUND_HOSTS];
    Wifi_AccessPoint accessPoints_[MAX_FOUND_HOSTS] = {}; // each found host's, to join it
    int foundCount_ = 0;
};
