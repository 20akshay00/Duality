// DsiWatcher: listens to a DSi running dlreceive or a debug build (dsi_link/protocol.h, "Watch"), on a
// thread of its own: log lines, panics, frame figures. Used by `tools/dlsend --watch` and by the
// editor's Output (docs/learning/remote-run.html, step R3). Windows, Linux and macOS
// (dsi_link/send/pc_socket.h).
//
// It finds the DSi by asking (Find), connects, and when the connection ends (the DSi starts a new
// build, or goes out of range) finds it again, since its address may change. It stops for good
// when told to, or when another watcher takes the DSi over (Replaced).

#pragma once

#include "dsi_link/send/watch_stream.h"

#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace dsi_link {

struct WatchEvent
{
    // A message from the DSi, or (isMessage false) a change of the link's state in `status`:
    // "Watching Alice's DSi at 192.168.137.36", "Lost the DSi", "No paired DSi found" ...
    bool isMessage = false;
    WatchMessage message;
    std::string status;
};

class DsiWatcher
{
public:
    using Handler = std::function<void(const WatchEvent &)>; // called on the watcher's thread

    ~DsiWatcher() { stop(); }

    // Starts watching. `mac`: the DSi to watch (12 hex digits), or "" for the first DSi found
    // that has a saved pairing code (sender.h, loadPairingCode).
    void start(const std::string &mac, Handler handler);
    void stop(); // returns once the thread has ended (within about a second)
    bool running() const { return running_; }

private:
    void work(std::string mac, Handler handler);
    // One connection, until it ends. False when it must not be retried (Replaced, or stopping).
    bool watchOnce(const std::string &address, uint32_t pairingCode, const Handler &handler);
    void wait(int millis); // sleeps, waking early when stopping

    std::thread thread_;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> running_{false};
};

} // namespace dsi_link
