// LinkServer: the DSi's end of the link (docs/remote-run.html, "The link"), shared by dlrun and
// every debug build (DL_LINK). It joins the access point saved in the DSi's Wi-Fi settings,
// answers the PC's Find, takes in builds (rom_receiver.h) and streams Watch messages to the PC
// that asks for them (watch_queue.h). Messages: link/protocol.h.
//
// Nothing here waits for the network: start() returns at once, and poll(), called once a frame,
// does whatever has become possible. Receiving a build is the exception: it takes seconds, and
// poll() returns once it's saved (buildSaved()) or refused.

#pragma once

#include "duality/platform/nds/remote/rom_receiver.h"
#include "duality/platform/nds/remote/watch_queue.h"

#include <nds/ndstypes.h>

namespace remote {

struct LinkServerHooks
{
    void (*note)(const char *line) = nullptr; // an event worth a line on a screen ("Wi-Fi: ...")
    RomProgress progress = nullptr;           // while a build arrives
    void (*beforeReceiving)() = nullptr;      // a build is about to arrive (stop the sound)
};

class LinkServer
{
public:
    // `programName` is what the watcher is told first ("dlrun", the game's name). Needs the SD
    // card mounted (fatInitDefault). False when Wi-Fi couldn't start; why is in problem().
    bool start(const char *programName, const LinkServerHooks &hooks);
    // Once a frame (it yields while waiting on the network, never for long).
    void poll();
    // Closes the sockets and turns Wi-Fi off; give the PC its last answer first (a few frames).
    void stop();

    // Queues a Watch message for the PC (watch_queue.h). Safe before Wi-Fi has connected.
    void queue(WatchKind kind, const void *payload, u32 bytes) { queue_.push(kind, payload, bytes); }

    bool buildSaved() const { return buildSaved_; } // run.nds is a new build: start it
    bool watched() const { return watcher_ >= 0; }

    // For a status screen.
    int wifiStatus() const { return wifiStatus_; } // ASSOCSTATUS_*, negative before the first
    const char *wifiStatusText() const;
    u32 address() const;                           // IPv4 (network order), 0 when not connected
    u32 pairingCode() const { return pairingCode_; }
    const char *ownerName() const { return ownerName_; }
    u32 buildsReceived() const { return buildsReceived_; }
    const char *lastResult() const { return lastResult_; } // of the last build sent
    const char *problem() const { return problem_; }

private:
    void note(const char *format, ...) __attribute__((format(printf, 2, 3)));
    bool openSockets();
    void answerFind();
    void acceptConnection();
    void startWatching(int client);
    void readOwnerName();

    LinkServerHooks hooks_;
    const char *programName_ = "";
    WatchQueue queue_;
    int udp_ = -1, tcpListen_ = -1, watcher_ = -1;
    bool started_ = false; // poll() has work to do
    bool wifiOn_ = false;  // Wifi_InitDefault succeeded; stop() turns it off
    bool socketsOpen_ = false;
    bool buildSaved_ = false;
    int wifiStatus_ = -1;
    long retryAt_ = 0, lastSent_ = 0; // time() seconds
    u32 pairingCode_ = 0, buildsReceived_ = 0;
    char ownerName_[11] = {};
    char macText_[13] = {};
    char lastResult_[33] = "none yet";
    const char *problem_ = nullptr;
};

} // namespace remote
