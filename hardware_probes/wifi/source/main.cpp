// Wi-Fi probe (step R0 of docs/learning/remote-run.html).
//
// Joins the access point saved in the console's Wi-Fi settings, shows its address, and answers
// the PC over UDP and TCP so hardware_probes/wifi/probe.ps1 can measure round trips and transfer speed.
// It also measures what the Wi-Fi library costs: heap bytes and the share of CPU time its
// interrupts take. It writes nothing to the SD card or to NAND.
//
// Top screen: status, redrawn every frame. Bottom screen: events, scrolling.
// START quits.

#include <nds.h>
#include <dswifi9.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <malloc.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {

constexpr u16 kUdpPort = 21100; // ping/pong and the hello broadcast
constexpr u16 kTcpPort = 21101; // throughput sink

PrintConsole topConsole;
PrintConsole bottomConsole;

// ---- CPU share: count loop turns until the next frame starts ----------------------------------
// The Wi-Fi library's IP stack (lwIP) runs in a cooperative thread on the ARM9: it runs only when
// the main thread yields. So every turn yields; a turn takes longer when the Wi-Fi thread has work
// (and when interrupt handlers run). Baseline = the mean over the frames before Wi-Fi starts.
// (The first version spun without yielding and starved the stack: TCP connections timed out.)
u32 spinUntilNextFrame()
{
    u32 turns = 0;
    while (REG_VCOUNT != 192) {
        cothread_yield();
        turns++;
    }
    while (REG_VCOUNT == 192) {
        cothread_yield();
        turns++;
    }
    return turns;
}

size_t heapInUse()
{
    return mallinfo().uordblks;
}

void setNonBlocking(int socketId)
{
    unsigned long on = 1;
    ioctl(socketId, FIONBIO, &on);
}

void logLine(const char* text)
{
    consoleSelect(&bottomConsole);
    printf("%s\n", text);
    consoleSelect(&topConsole);
}

const char* securityName(Wifi_ApSecurityType type)
{
    switch (type) {
    case AP_SECURITY_OPEN: return "open";
    case AP_SECURITY_WEP: return "WEP";
    case AP_SECURITY_WPA: return "WPA";
    case AP_SECURITY_WPA2: return "WPA2";
    }
    return "?";
}

// After a failed connection: list what the radio can see, and which of it is saved in the
// console's settings (WFLAG_APDATA_CONFIG_IN_WFC).
void listVisibleAccessPoints()
{
    logLine("Scanning 3 s for networks...");
    Wifi_ScanMode();
    for (int frame = 0; frame < 180; frame++)
        swiWaitForVBlank();
    int count = Wifi_GetNumAP();
    char line[64];
    for (int i = 0; i < count; i++) {
        Wifi_AccessPoint ap;
        if (Wifi_GetAPData(i, &ap) != 0)
            continue;
        snprintf(line, sizeof line, "%-18.18s ch%2d %-4s%s", ap.ssid, ap.channel,
                 securityName(ap.security_type),
                 (ap.flags & WFLAG_APDATA_CONFIG_IN_WFC) ? " SAVED" : "");
        logLine(line);
    }
    snprintf(line, sizeof line, "%d networks seen.", count);
    logLine(line);
}

struct Sockets {
    int udp = -1;
    int tcpListen = -1;
    int tcpClient = -1;
    u32 tcpBytes = 0;
    u32 tcpStartTick = 0; // frame counter when the client connected
    u32 pongs = 0;
};

void openSockets(Sockets& sockets)
{
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;

    char line[64];
    auto check = [&line](const char* what, int result) {
        if (result < 0) {
            snprintf(line, sizeof line, "%s failed, errno %d", what, errno);
            logLine(line);
        }
    };

    sockets.udp = socket(AF_INET, SOCK_DGRAM, 0);
    check("UDP socket", sockets.udp);
    address.sin_port = htons(kUdpPort);
    check("UDP bind", bind(sockets.udp, reinterpret_cast<sockaddr*>(&address), sizeof address));
    int yes = 1;
    check("UDP broadcast", setsockopt(sockets.udp, SOL_SOCKET, SO_BROADCAST, &yes, sizeof yes));
    setNonBlocking(sockets.udp);

    sockets.tcpListen = socket(AF_INET, SOCK_STREAM, 0);
    check("TCP socket", sockets.tcpListen);
    address.sin_port = htons(kTcpPort);
    check("TCP bind", bind(sockets.tcpListen, reinterpret_cast<sockaddr*>(&address), sizeof address));
    check("TCP listen", listen(sockets.tcpListen, 1));
    setNonBlocking(sockets.tcpListen);

    snprintf(line, sizeof line, "UDP %u, TCP %u open.", kUdpPort, kTcpPort);
    logLine(line);
}

// UDP: "ping N" -> "pong N". TCP: read and count until the PC closes, then answer with the count.
void serviceSockets(Sockets& sockets, u32 frame)
{
    char buffer[1460];
    sockaddr_in from;
    socklen_t fromLength = sizeof from;
    int received = recvfrom(sockets.udp, buffer, sizeof buffer - 1, 0,
                            reinterpret_cast<sockaddr*>(&from), &fromLength);
    if (received > 5 && memcmp(buffer, "ping ", 5) == 0) {
        buffer[received] = 0;
        char reply[64];
        int length = snprintf(reply, sizeof reply, "pong %s", buffer + 5);
        sendto(sockets.udp, reply, length, 0, reinterpret_cast<sockaddr*>(&from), fromLength);
        sockets.pongs++;
    }

    // Hello broadcast once a second, so the PC can find the console without typing its address.
    if (frame % 60 == 0) {
        sockaddr_in everyone = {};
        everyone.sin_family = AF_INET;
        everyone.sin_port = htons(kUdpPort);
        everyone.sin_addr.s_addr = INADDR_BROADCAST;
        char hello[48];
        int length = snprintf(hello, sizeof hello, "duality-probe %s", inet_ntoa(in_addr{Wifi_GetIP()}));
        sendto(sockets.udp, hello, length, 0, reinterpret_cast<sockaddr*>(&everyone), sizeof everyone);
    }

    if (sockets.tcpClient < 0) {
        int client = accept(sockets.tcpListen, nullptr, nullptr);
        if (client >= 0) {
            setNonBlocking(client);
            sockets.tcpClient = client;
            sockets.tcpBytes = 0;
            sockets.tcpStartTick = frame;
            logLine("TCP client connected.");
        }
        return;
    }
    // Drain everything that has arrived this frame.
    for (;;) {
        int got = recv(sockets.tcpClient, buffer, sizeof buffer, 0);
        if (got > 0) {
            sockets.tcpBytes += got;
            continue;
        }
        if (got == 0) { // the PC closed its sending side: report and close
            u32 frames = frame - sockets.tcpStartTick;
            u32 kbPerSecond = frames ? sockets.tcpBytes / 1024 * 60 / frames : 0;
            char reply[64];
            int length = snprintf(reply, sizeof reply, "got %lu bytes in %lu frames\n",
                                  static_cast<unsigned long>(sockets.tcpBytes),
                                  static_cast<unsigned long>(frames));
            send(sockets.tcpClient, reply, length, 0);
            closesocket(sockets.tcpClient);
            sockets.tcpClient = -1;
            char line[64];
            snprintf(line, sizeof line, "TCP: %lu KB, ~%lu KB/s",
                     static_cast<unsigned long>(sockets.tcpBytes / 1024),
                     static_cast<unsigned long>(kbPerSecond));
            logLine(line);
        }
        break; // got < 0: nothing more this frame (EWOULDBLOCK) or an error
    }
}

} // namespace

int main()
{
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&topConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    consoleInit(&bottomConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);
    consoleSelect(&topConsole);

    // Baseline CPU, before the Wi-Fi library exists.
    u32 baselineSum = 0;
    for (int frame = 0; frame < 60; frame++)
        baselineSum += spinUntilNextFrame();
    const u32 baseline = baselineSum / 60;

    const size_t heapBefore = heapInUse();
    logLine("Starting Wi-Fi (DSi mode if on a DSi)...");
    if (!Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY)) {
        logLine("Wifi_InitDefault failed.");
        for (;;) swiWaitForVBlank();
    }
    const size_t heapAfterInit = heapInUse();
    Wifi_AutoConnect();

    Sockets sockets;
    int lastStatus = -1;
    bool socketsOpen = false;
    size_t heapConnected = 0;
    u32 cpuSum = 0, cpuFrames = 0, cpuShown = 0;

    for (u32 frame = 0;; frame++) {
        scanKeys();
        if (keysDown() & KEY_START)
            break;

        int status = Wifi_AssocStatus();
        if (status != lastStatus) {
            char line[64];
            snprintf(line, sizeof line, "Status: %s", ASSOCSTATUS_STRINGS[status]);
            logLine(line);
            lastStatus = status;
            if (status == ASSOCSTATUS_CANNOTCONNECT)
                listVisibleAccessPoints();
        }
        if (status == ASSOCSTATUS_ASSOCIATED && !socketsOpen) {
            openSockets(sockets);
            socketsOpen = true;
            heapConnected = heapInUse();
        }
        if (socketsOpen)
            serviceSockets(sockets, frame);

        // Status screen.
        u8 mac[6] = {};
        Wifi_GetData(WIFIGETDATA_MACADDRESS, sizeof mac, mac);
        in_addr gateway = {}, mask = {}, dns1 = {}, dns2 = {};
        in_addr ip = Wifi_GetIPInfo(&gateway, &mask, &dns1, &dns2);
        printf("\x1b[0;0HDuality Wi-Fi probe (R0)\n\n");
        printf("Console   %-22s\n", isDSiMode() ? "DSi mode" : "DS mode");
        printf("Status    %-22s\n", ASSOCSTATUS_STRINGS[status]);
        printf("MAC       %02x:%02x:%02x:%02x:%02x:%02x\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        printf("IP        %-22s\n", status == ASSOCSTATUS_ASSOCIATED ? inet_ntoa(ip) : "-");
        printf("Gateway   %-22s\n", status == ASSOCSTATUS_ASSOCIATED ? inet_ntoa(gateway) : "-");
        printf("Signal    %-6d\n", Wifi_GetData(WIFIGETDATA_RSSI, 0, nullptr));
        printf("\nHeap by Wi-Fi\n");
        printf(" after init   %6lu KB\n", static_cast<unsigned long>((heapAfterInit - heapBefore) / 1024));
        printf(" connected    %6lu KB\n", static_cast<unsigned long>(heapConnected ? (heapConnected - heapBefore) / 1024 : 0));
        printf(" now          %6lu KB\n", static_cast<unsigned long>((heapInUse() - heapBefore) / 1024));
        printf("CPU by Wi-Fi  %3lu %%  \n", static_cast<unsigned long>(cpuShown));
        printf("UDP pongs     %6lu\n", static_cast<unsigned long>(sockets.pongs));
        printf("\nSTART: quit\n");

        // CPU share, averaged over a second.
        cpuSum += spinUntilNextFrame();
        if (++cpuFrames == 60) {
            u32 mean = cpuSum / 60;
            cpuShown = mean >= baseline ? 0 : (baseline - mean) * 100 / baseline;
            cpuSum = 0;
            cpuFrames = 0;
        }
    }

    if (sockets.tcpClient >= 0) closesocket(sockets.tcpClient);
    if (sockets.tcpListen >= 0) closesocket(sockets.tcpListen);
    if (sockets.udp >= 0) closesocket(sockets.udp);
    Wifi_DisconnectAP();
    Wifi_Deinit();
    return 0;
}
