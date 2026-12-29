// See link_server.h.

#if defined(DL_LINK)

#include "duality/platform/nds/dsi_link/link_server.h"

#include "duality/platform/nds/dsi_link/socket_io.h"

#include <nds.h>
#include <dswifi9.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace dsi_link {

namespace {

constexpr int HEADER_TIMEOUT_SECONDS = 5; // from connecting to a complete ConnectionHeader

} // namespace

void LinkServer::note(const char *format, ...)
{
    char line[96];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (length < 0)
        return;
    if (length >= int(sizeof line))
        length = sizeof line - 1;
    if (hooks_.note)
        hooks_.note(line);
    queue_.push(WatchKind::Log, line, u32(length));
}

bool LinkServer::start(const char *programName, const LinkServerHooks &hooks)
{
    programName_ = programName;
    hooks_ = hooks;
    if (prepareRomFolder())
        note("Restored run.nds from an interrupted swap.");
    pairingCode_ = loadOrMakePairingCode();
    readOwnerName();
    // Joins the access point in the background; INIT_ONLY: no blocking wait for it here.
    if (!Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY))
    {
        problem_ = "Wifi_InitDefault failed";
        return false;
    }
    wifiOn_ = true;
    Wifi_AutoConnect();
    started_ = true;
    return true;
}

void LinkServer::readOwnerName()
{
    u32 length = PersonalData->nameLen;
    if (length > 10)
        length = 10;
    for (u32 i = 0; i < length; i++)
    {
        s16 character = PersonalData->name[i];
        ownerName_[i] = (character > ' ' && character < 127) ? char(character) : '?';
    }
    ownerName_[length] = 0;
    if (length == 0)
        strcpy(ownerName_, "DSi");
}

const char *LinkServer::wifiStatusText() const
{
    return wifiStatus_ < 0 ? "off" : ASSOCSTATUS_STRINGS[wifiStatus_];
}

u32 LinkServer::address() const
{
    // Wifi_GetIP, not Wifi_GetIPInfo: that one writes through all four pointers unchecked, so
    // nullptr arguments write to address 0 (a data abort).
    return wifiStatus_ == ASSOCSTATUS_ASSOCIATED ? u32(Wifi_GetIP()) : 0;
}

bool LinkServer::openSockets()
{
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;

    udp_ = socket(AF_INET, SOCK_DGRAM, 0);
    address.sin_port = htons(LINK_UDP_PORT);
    if (udp_ < 0 || bind(udp_, reinterpret_cast<sockaddr *>(&address), sizeof address) < 0)
        return false;
    // Without SO_BROADCAST this lwIP build drops broadcast datagrams for the socket, so the PC's
    // Find (sent to 192.168.137.255) would never arrive; only a Find sent to our address would.
    int yes = 1;
    setsockopt(udp_, SOL_SOCKET, SO_BROADCAST, &yes, sizeof yes);
    setNonBlocking(udp_);

    tcpListen_ = socket(AF_INET, SOCK_STREAM, 0);
    address.sin_port = htons(LINK_TCP_PORT);
    if (tcpListen_ < 0 || bind(tcpListen_, reinterpret_cast<sockaddr *>(&address), sizeof address) < 0 ||
        listen(tcpListen_, 2) < 0)
        return false;
    setNonBlocking(tcpListen_);
    return true;
}

void LinkServer::answerFind()
{
    char buffer[64];
    sockaddr_in from;
    socklen_t fromLength = sizeof from;
    int received = recvfrom(udp_, buffer, sizeof buffer - 1, 0, reinterpret_cast<sockaddr *>(&from), &fromLength);
    if (received <= 0)
        return;
    buffer[received] = 0;
    if (strncmp(buffer, FIND_PREFIX, sizeof FIND_PREFIX - 1) != 0)
        return;
    char hello[64];
    int length = snprintf(hello, sizeof hello, "%s %lu %s %s", HELLO_PREFIX,
                          static_cast<unsigned long>(LINK_VERSION), macText_, ownerName_);
    sendto(udp_, hello, length, 0, reinterpret_cast<sockaddr *>(&from), fromLength);
}

void LinkServer::startWatching(int client)
{
    if (watcher_ >= 0)
    {
        // One watcher at a time: the newest wins, and the old one is told not to come back.
        u8 replaced[sizeof(MessageHeader)];
        encodeMessage(WatchKind::Replaced, nullptr, 0, replaced);
        sendAll(watcher_, replaced, sizeof replaced, 1);
        closesocket(watcher_);
    }
    watcher_ = client;
    queue_.startNewWatcher();
    // The program's name goes first, ahead of anything queued.
    u8 program[sizeof(MessageHeader) + 32];
    u32 bytes = encodeMessage(WatchKind::Program, programName_, u32(strnlen(programName_, 32)), program);
    if (!sendText(client, "watching\n") || !sendAll(client, program, bytes, 2))
    {
        closesocket(client);
        watcher_ = -1;
        return;
    }
    lastSent_ = long(time(nullptr));
    note("A PC is watching.");
}

void LinkServer::acceptConnection()
{
    int client = accept(tcpListen_, nullptr, nullptr);
    if (client < 0)
        return;
    setNonBlocking(client);
    ConnectionHeader header;
    const char *refused = nullptr;
    if (!receiveExactly(client, &header, sizeof header, HEADER_TIMEOUT_SECONDS))
        refused = "no header";
    else if (header.magic != ROM_MAGIC && header.magic != WATCH_MAGIC && header.magic != QUIT_MAGIC)
        refused = "not a duality link";
    else if (header.version != LINK_VERSION)
        refused = "link version differs; update dlreceive.nds";
    else if (header.pairingCode != pairingCode_)
        refused = "wrong pairing code";
    if (refused)
    {
        char reply[64];
        snprintf(reply, sizeof reply, "error %s\n", refused);
        sendText(client, reply);
        closesocket(client);
        note("Refused a connection: %s.", refused);
        return;
    }
    if (header.magic == WATCH_MAGIC)
    {
        startWatching(client);
        return;
    }
    if (header.magic == QUIT_MAGIC)
    {
        sendText(client, hooks_.quittable ? "ok\n" : "error no game to quit (dlreceive is running)\n");
        closesocket(client);
        if (hooks_.quittable)
        {
            quitAsked_ = true;
            note("The PC asked the game to quit.");
        }
        return;
    }

    note("Receiving %lu KB...", static_cast<unsigned long>(header.romSize / 1024));
    if (hooks_.beforeReceiving)
        hooks_.beforeReceiving();
    if (const char *refusedRom = rom_.begin(client, header, pairingCode_))
    {
        closesocket(client);
        snprintf(lastResult_, sizeof lastResult_, "%s", refusedRom);
        note("Build: %s.", refusedRom);
        return;
    }
    romClient_ = client;
    expectedCrc_ = header.romCrc32;
    continueReceiving();
}

void LinkServer::continueReceiving()
{
    if (!rom_.step(receiveBudgetMicros_))
        return; // more next frame
    closesocket(romClient_);
    romClient_ = -1;
    const char *failure = rom_.failure();
    snprintf(lastResult_, sizeof lastResult_, "%s", failure ? failure : "saved run.nds");
    if (failure)
    {
        note("Build: %s.", failure);
        return;
    }
    buildsReceived_++;
    note("Saved run.nds (CRC %08lX).", static_cast<unsigned long>(expectedCrc_));
    buildSaved_ = true;
}

void LinkServer::poll()
{
    if (!started_)
        return;
    int status = Wifi_AssocStatus();
    if (status != wifiStatus_)
    {
        wifiStatus_ = status;
        note("Wi-Fi: %s", ASSOCSTATUS_STRINGS[status]);
        if (status == ASSOCSTATUS_CANNOTCONNECT)
            retryAt_ = long(time(nullptr)) + 5;
    }
    if (status == ASSOCSTATUS_CANNOTCONNECT && long(time(nullptr)) >= retryAt_)
    {
        note("Trying again.");
        Wifi_AutoConnect();
        wifiStatus_ = -2; // differs from every status: the next one gets its line
        return;
    }
    if (status == ASSOCSTATUS_ASSOCIATED && !socketsOpen_)
    {
        // The MAC address reads as zeros until the radio has started: read it now.
        u8 mac[6] = {};
        Wifi_GetData(WIFIGETDATA_MACADDRESS, sizeof mac, mac);
        snprintf(macText_, sizeof macText_, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3],
                 mac[4], mac[5]);
        if (!openSockets())
        {
            problem_ = "can't open the link's sockets";
            note("Can't open the link's sockets.");
            started_ = false; // stop polling
            return;
        }
        socketsOpen_ = true;
        in_addr ip = {address()};
        note("Ready at %s.", inet_ntoa(ip));
    }
    if (!socketsOpen_)
        return;
    if (romClient_ >= 0)
        continueReceiving(); // one build at a time: no Find answered, nothing accepted meanwhile
    else
    {
        answerFind();
        acceptConnection();
    }
    if (watcher_ < 0)
        return;
    long now = long(time(nullptr));
    if (queue_.empty() && now > lastSent_)
        queue_.push(WatchKind::Alive, nullptr, 0); // at least once a second
    bool hadSomething = !queue_.empty();
    if (!queue_.flush(watcher_))
    {
        closesocket(watcher_);
        watcher_ = -1;
        return;
    }
    if (hadSomething)
        lastSent_ = now;
}

void LinkServer::stop()
{
    if (romClient_ >= 0)
        closesocket(romClient_);
    romClient_ = -1;
    if (watcher_ >= 0)
        closesocket(watcher_);
    if (tcpListen_ >= 0)
        closesocket(tcpListen_);
    if (udp_ >= 0)
        closesocket(udp_);
    watcher_ = tcpListen_ = udp_ = -1;
    socketsOpen_ = false;
    if (wifiOn_)
    {
        Wifi_DisconnectAP();
        Wifi_Deinit();
    }
    wifiOn_ = started_ = false;
    wifiStatus_ = -1;
}

} // namespace dsi_link

#endif // DL_LINK
