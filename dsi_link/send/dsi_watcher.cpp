// See dsi_watcher.h.

#include "dsi_link/send/dsi_watcher.h"

#include <chrono>

#include "dsi_link/send/pc_socket.h"
#include "dsi_link/send/sender.h"

namespace dsi_link {

namespace {

constexpr int FIND_MILLIS = 1500;
constexpr int SILENCE_MILLIS = 5000; // the DSi sends at least once a second (Alive)
constexpr unsigned long READ_SLICE_MILLIS = 250; // how often a blocked read checks for stop()

} // namespace

void DsiWatcher::start(const std::string &mac, Handler handler)
{
    stop();
    stopping_ = false;
    running_ = true;
    thread_ = std::thread([this, mac, handler] { work(mac, handler); });
}

void DsiWatcher::stop()
{
    stopping_ = true;
    if (thread_.joinable())
        thread_.join();
    running_ = false;
}

void DsiWatcher::wait(int millis)
{
    for (int waited = 0; waited < millis && !stopping_; waited += 100)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

void DsiWatcher::work(std::string mac, Handler handler)
{
    auto status = [&](const std::string &text) {
        WatchEvent event;
        event.status = text;
        handler(event);
    };
    std::string lastStatus;
    auto statusOnce = [&](const std::string &text) { // a repeated state isn't news
        if (text != lastStatus)
            status(text);
        lastStatus = text;
    };

    while (!stopping_)
    {
        std::string error;
        std::vector<FoundDsi> found = findDsis(FIND_MILLIS, error);
        const FoundDsi *chosen = nullptr;
        uint32_t code = 0;
        for (const FoundDsi &dsi : found)
        {
            uint32_t saved = loadPairingCode(dsi.mac);
            if ((mac.empty() || dsi.mac == mac) && saved != 0 && dsi.linkVersion == LINK_VERSION)
            {
                chosen = &dsi;
                code = saved;
                break;
            }
        }
        if (!chosen)
        {
            if (!error.empty())
                statusOnce("Can't look for the DSi: " + error);
            else if (!found.empty() && found[0].linkVersion != LINK_VERSION)
                statusOnce("The DSi runs an older link (version " + std::to_string(found[0].linkVersion) +
                           "): copy the new dlreceive.nds to its SD card");
            else if (!found.empty())
                statusOnce("Found a DSi with no saved pairing code: Play on it once from the editor (target DSi), or tools\\dlsend --code");
            else
                statusOnce("Looking for the DSi (dlreceive or a debug build, on the same network)...");
            wait(1000);
            continue;
        }
        lastStatus = "Watching " + chosen->ownerName + "'s DSi at " + chosen->address;
        status(lastStatus);
        if (!watchOnce(chosen->address, code, handler))
            break;
        if (!stopping_)
            statusOnce("Lost the DSi; looking for it again...");
        wait(1000);
    }
    running_ = false;
}

bool DsiWatcher::watchOnce(const std::string &address, uint32_t pairingCode, const Handler &handler)
{
    auto status = [&](const std::string &text) {
        WatchEvent event;
        event.status = text;
        handler(event);
    };
    if (!startSockets())
    {
        status("The network sockets didn't start");
        return false;
    }
    SocketHandle tcp(openSocket(SOCK_STREAM, IPPROTO_TCP));
    if (tcp.id == NO_SOCKET)
        return true;
    if (!connectWithTimeout(tcp.id, address, LINK_TCP_PORT, 3000).empty())
        return true;

    ConnectionHeader header = {WATCH_MAGIC, LINK_VERSION, pairingCode, 0, 0};
    if (sendBytes(tcp.id, &header, sizeof header) != int(sizeof header))
        return true;
    std::string line;
    setReceiveTimeout(tcp.id, 5000);
    if (!receiveLine(tcp.id, line))
        return true;
    if (line != "watching")
    {
        status("The DSi refused: " + (line.rfind("error ", 0) == 0 ? line.substr(6) : line));
        wait(4000);
        return true;
    }

    WatchStream stream;
    setReceiveTimeout(tcp.id, READ_SLICE_MILLIS);
    int silentMillis = 0;
    while (!stopping_)
    {
        uint8_t bytes[2048];
        int got = recv(tcp.id, reinterpret_cast<char *>(bytes), sizeof bytes, 0);
        if (got == 0)
            return true; // the DSi closed the connection
        if (got < 0)
        {
            if (!receiveTimedOut())
                return true;
            silentMillis += int(READ_SLICE_MILLIS);
            if (silentMillis >= SILENCE_MILLIS)
                return true; // gone without a word (out of range, switched off)
            continue;
        }
        silentMillis = 0;
        std::vector<WatchMessage> messages;
        bool intact = stream.feed(bytes, size_t(got), messages);
        for (const WatchMessage &message : messages)
        {
            if (message.kind == WatchKind::Replaced)
            {
                status("Another program on a PC is watching the DSi now; stopped watching here");
                return false;
            }
            WatchEvent event;
            event.isMessage = true;
            event.message = message;
            handler(event);
        }
        if (!intact)
        {
            status("The DSi sent something this link doesn't understand; reconnecting");
            return true;
        }
    }
    return false;
}

} // namespace dsi_link
