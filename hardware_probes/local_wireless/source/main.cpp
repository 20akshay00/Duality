// Local wireless probe (C3a step 1, docs/console-plan.md).
//
// One console hosts, the others join, over dswifi's local multiplayer mode (no access point).
// The host sends one CMD packet per frame; each client answers each CMD with a REPLY that echoes the
// newest CMD number it has seen. Both sides print what lockstep needs to know:
// - round trips in frames (host sends CMD n, later receives a REPLY echoing n),
// - lost packets (CMD numbers a client never saw; frames a client sent no REPLY),
// - the longest run of frames without a packet (sets the input delay D and the disconnect limit),
// - corrupt packets (every byte past the header follows a pattern the receiver checks),
// - whether dswifi accepts the chosen packet sizes.
//
// Start: after 3 seconds the probe picks a role by itself: it joins a host if it finds one, otherwise
// it hosts. A hosts now, B joins now, SELECT changes the size preset first (both consoles must use the
// same one). While running: X opens or closes the lobby (host), Y clears the counters, START quits.
// Every second a summary line goes to the emulator's log (stderr, no$gba debug output).
//
// Top screen: status, redrawn every frame. Bottom screen: events, scrolling.

#include <nds.h>
#include <dswifi9.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace {

constexpr u32 kGameId = 0x44554C41; // "DULA"; clients list only hosts with this ID
constexpr u32 kMagicCmd = 0x434D4421;
constexpr u32 kMagicReply = 0x52504C59;
constexpr int kMaxAid = 16; // association IDs 1..15; index 0 unused

struct SizePreset {
    const char* name;
    int maxClients;
    int hostBytes;   // CMD payload, host -> every client
    int clientBytes; // REPLY payload, client -> host
};

// 276 / 227 are the plan's worked-out limits (from dswifi's buffer sizes); 276 / 226 checks whether an
// odd REPLY size matters (228 is refused); the last is one byte past the limits, which dswifi should reject.
constexpr SizePreset kPresets[] = {
    {"4 players, 16/16", 3, 16, 16},
    {"4 players, 64/64", 3, 64, 64},
    {"4 players, 276/227", 3, 276, 227},
    {"4 players, 276/226", 3, 276, 226},
    {"16 players, 276/227", 15, 276, 227},
    {"4 players, 277/228", 3, 277, 228},
    {"4 players, 128/128", 3, 128, 128},
};
constexpr int kPresetCount = sizeof kPresets / sizeof kPresets[0];
#ifndef PROBE_PRESET
#define PROBE_PRESET 6 // 128/128, the size lockstep needs; build.cmd DEFINES=-DPROBE_PRESET=N starts with another preset
#endif
constexpr int kDefaultPreset = PROBE_PRESET;

constexpr int kHeaderBytes = 12; // magic, sequence number, echo (or 0)
constexpr int kRttBuckets = 8;   // 0..6 frames, then "7 or more"

PrintConsole topConsole;
PrintConsole bottomConsole;

// ---- Fill and check the pattern after the header --------------------------------------------------
// Byte i of a packet with number n is (n * 7 + i) & 0xFF: a lost, stale or mixed-up packet fails.
void fillPattern(u8* packet, int bytes, u32 number)
{
    for (int i = kHeaderBytes; i < bytes; i++)
        packet[i] = u8(number * 7 + u32(i));
}

bool patternHolds(const u8* packet, int bytes, u32 number)
{
    for (int i = kHeaderBytes; i < bytes; i++)
        if (packet[i] != u8(number * 7 + u32(i)))
            return false;
    return true;
}

void writeHeader(u8* packet, u32 magic, u32 number, u32 echo)
{
    memcpy(packet, &magic, 4);
    memcpy(packet + 4, &number, 4);
    memcpy(packet + 8, &echo, 4);
}

void readHeader(const u8* packet, u32& magic, u32& number, u32& echo)
{
    memcpy(&magic, packet, 4);
    memcpy(&number, packet + 4, 4);
    memcpy(&echo, packet + 8, 4);
}

// ---- State written by the packet handlers ------------------------------------------------------------
// The handlers run in an interrupt: they only copy and count. The main loop reads these.
volatile int gPreset = kDefaultPreset;
u8 gRxBuffer[512];

// Host side, per association ID.
struct ClientStats {
    u32 replies;
    u32 corrupt;          // wrong magic, size or pattern
    u32 wrongSize;        // length not the preset's client size
    u32 rtt[kRttBuckets]; // round trips in frames
    u32 rttMax;
    bool repliedThisFrame;
    u32 framesWithoutReply; // counted by the main loop while connected
    u32 currentGap;
    u32 longestGap;
    u32 dataPackets;
    u32 badMagic;       // of corrupt: the header's magic is wrong
    u32 lastGoodNumber; // REPLY number of the last packet that passed
    u32 badFirstMin = 0xFFFF; // range of the first wrong byte's offset over all corrupt packets
    u32 badFirstMax;
    u32 badBytesMax; // most wrong bytes in one packet
};
volatile u32 gHostSequence; // number of the newest CMD sent
ClientStats gClients[kMaxAid];

void logLine(const char* format, ...) __attribute__((format(printf, 1, 2)));

// The first corrupt REPLY, copied whole so the main loop can print what went wrong with it.
struct BadSample {
    bool captured;
    bool printed;
    int length;
    u32 hostSequence;
    u32 previousNumber;
    u8 bytes[512];
};
BadSample gBadSample;

// Byte i of packet n is (n * 7 + i) & 0xFF, so a byte b at i came from a packet whose number's low
// byte is (b - i) * 183 (183 is 7's inverse mod 256).
u8 impliedNumber(u8 byte, int index)
{
    return u8((u32(byte) - u32(index)) * 183u);
}

void printBadSample()
{
    BadSample& s = gBadSample;
    if (!s.captured || s.printed)
        return;
    s.printed = true;
    u32 magic, number, echo;
    readHeader(s.bytes, magic, number, echo);
    logLine("BAD len %d magic %08lX", s.length, (unsigned long)magic);
    logLine(" num %lu echo %lu prev ok %lu host %lu", (unsigned long)number, (unsigned long)echo,
            (unsigned long)s.previousNumber, (unsigned long)s.hostSequence);
    int first = -1;
    int count = 0;
    for (int i = kHeaderBytes; i < s.length && i < int(sizeof s.bytes); i++) {
        if (s.bytes[i] != u8(number * 7 + u32(i))) {
            if (first < 0)
                first = i;
            count++;
        }
    }
    if (first >= 0)
        logLine(" first bad byte %d of %d (%d wrong): got %02X want %02X, from num ..%02X", first,
                s.length, count, s.bytes[first], u8(number * 7 + u32(first)),
                impliedNumber(s.bytes[first], first));
    if (first >= 0 && first + 1 < s.length)
        logLine(" last byte %d from num ..%02X", s.length - 1,
                impliedNumber(s.bytes[s.length - 1], s.length - 1));
}

void hostPacketHandler(Wifi_MPPacketType type, int aid, int address, int length)
{
    if (aid <= 0 || aid >= kMaxAid)
        return;
    ClientStats& client = gClients[aid];
    if (type != WIFI_MPTYPE_REPLY) {
        client.dataPackets++;
        return;
    }
    int bytes = length > int(sizeof gRxBuffer) ? int(sizeof gRxBuffer) : length;
    Wifi_RxRawReadPacket(address, bytes, gRxBuffer);
    client.replies++;
    client.repliedThisFrame = true;
    if (length != kPresets[gPreset].clientBytes)
        client.wrongSize++;
    u32 magic, number, echo;
    readHeader(gRxBuffer, magic, number, echo);
    if (magic != kMagicReply || !patternHolds(gRxBuffer, bytes, number)) {
        client.corrupt++;
        if (magic != kMagicReply)
            client.badMagic++;
        for (int i = kHeaderBytes, wrong = 0; i < bytes; i++) {
            if (gRxBuffer[i] == u8(number * 7 + u32(i)))
                continue;
            if (wrong++ == 0) {
                if (u32(i) < client.badFirstMin) client.badFirstMin = u32(i);
                if (u32(i) > client.badFirstMax) client.badFirstMax = u32(i);
            }
            if (u32(wrong) > client.badBytesMax) client.badBytesMax = u32(wrong);
        }
        if (!gBadSample.captured) {
            memcpy(gBadSample.bytes, gRxBuffer, bytes);
            gBadSample.length = length;
            gBadSample.hostSequence = gHostSequence;
            gBadSample.previousNumber = client.lastGoodNumber;
            gBadSample.captured = true;
        }
        return;
    }
    client.lastGoodNumber = number;
    u32 rtt = gHostSequence - echo;
    client.rtt[rtt < kRttBuckets ? rtt : kRttBuckets - 1]++;
    if (rtt > client.rttMax)
        client.rttMax = rtt;
}

// Client side.
struct HostStats {
    u32 cmds;
    u32 corrupt;
    u32 wrongSize;
    u32 lostCmds; // gaps in the CMD numbers
    u32 newestSequence;
    bool cmdThisFrame;
    u32 framesWithoutCmd;
    u32 currentGap;
    u32 longestGap;
    u32 dataPackets;
};
HostStats gHost;

void clientPacketHandler(Wifi_MPPacketType type, int address, int length)
{
    if (type != WIFI_MPTYPE_CMD) {
        gHost.dataPackets++;
        return;
    }
    int bytes = length > int(sizeof gRxBuffer) ? int(sizeof gRxBuffer) : length;
    Wifi_RxRawReadPacket(address, bytes, gRxBuffer);
    gHost.cmds++;
    gHost.cmdThisFrame = true;
    if (length != kPresets[gPreset].hostBytes)
        gHost.wrongSize++;
    u32 magic, number, echo;
    readHeader(gRxBuffer, magic, number, echo);
    if (magic != kMagicCmd || !patternHolds(gRxBuffer, bytes, number)) {
        gHost.corrupt++;
        return;
    }
    if (gHost.newestSequence != 0 && number > gHost.newestSequence + 1)
        gHost.lostCmds += number - gHost.newestSequence - 1;
    if (number > gHost.newestSequence)
        gHost.newestSequence = number;
}

void clearCounters()
{
    int savedIrq = enterCriticalSection();
    for (ClientStats& client : gClients)
        client = ClientStats{};
    u32 newest = gHost.newestSequence;
    gHost = HostStats{};
    gHost.newestSequence = newest;
    leaveCriticalSection(savedIrq);
}

// ---- Output -------------------------------------------------------------------------------------------
void logLine(const char* format, ...) __attribute__((format(printf, 1, 2)));
void logLine(const char* format, ...)
{
    char line[96];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    consoleSelect(&bottomConsole);
    printf("%s\n", line);
    consoleSelect(&topConsole);
    fprintf(stderr, "[lw] %s\n", line);
}

bool waitForMode(const char* what)
{
    for (int frame = 0; frame < 300; frame++) {
        if (Wifi_LibraryModeReady())
            return true;
        swiWaitForVBlank();
    }
    logLine("%s: mode not ready after 5 s", what);
    return false;
}

// ---- Roles --------------------------------------------------------------------------------------------
enum class Role { Choosing, Host, Client, Failed };

bool startHost()
{
    const SizePreset& preset = kPresets[gPreset];
    int result = Wifi_MultiplayerHostMode(preset.maxClients, preset.hostBytes, preset.clientBytes);
    logLine("HostMode(%d, %d, %d) -> %d", preset.maxClients, preset.hostBytes, preset.clientBytes,
            result);
    if (result != 0)
        return false;
    if (!waitForMode("host"))
        return false;
    Wifi_MultiplayerFromClientSetPacketHandler(hostPacketHandler);
    Wifi_SetChannel(6);
    Wifi_MultiplayerAllowNewClients(true);
    result = Wifi_BeaconStart("duality-lw-probe", kGameId);
    logLine("BeaconStart -> %d; hosting on ch 6", result);
    return result == 0;
}

// Client mode and scanning. Returns true once the scan runs.
bool startScanning()
{
    const SizePreset& preset = kPresets[gPreset];
    int result = Wifi_MultiplayerClientMode(preset.clientBytes);
    logLine("ClientMode(%d) -> %d", preset.clientBytes, result);
    if (result != 0)
        return false;
    if (!waitForMode("client"))
        return false;
    Wifi_MultiplayerFromHostSetPacketHandler(clientPacketHandler);
    Wifi_ScanModeFilter(WSCAN_LIST_NDS_HOSTS);
    Wifi_ScanMode();
    return true;
}

// Index of the first host with our game ID that takes players, or -1.
int findHost(Wifi_AccessPoint& found)
{
    int count = Wifi_GetNumAP();
    for (int i = 0; i < count; i++) {
        Wifi_AccessPoint ap;
        if (Wifi_GetAPData(i, &ap) != WIFI_RETURN_OK)
            continue;
        if (!(ap.flags & WFLAG_APDATA_NINTENDO_TAG) || ap.nintendo.game_id != kGameId)
            continue;
        if (!ap.nintendo.allows_connections)
            continue;
        found = ap;
        return i;
    }
    return -1;
}

bool joinHost(const Wifi_AccessPoint& ap)
{
    logLine("Joining %.16s ch %d (%d/%d players)", ap.ssid, ap.channel, ap.nintendo.players_current,
            ap.nintendo.players_max);
    Wifi_AccessPoint target = ap;
    if (Wifi_ConnectOpenAP(&target) != 0) {
        logLine("ConnectOpenAP failed");
        return false;
    }
    int last = -1;
    for (int frame = 0; frame < 600; frame++) {
        int status = Wifi_AssocStatus();
        if (status != last) {
            logLine("  %s (frame %d)", ASSOCSTATUS_STRINGS[status], frame);
            last = status;
        }
        if (status == ASSOCSTATUS_ASSOCIATED)
            return true;
        if (status == ASSOCSTATUS_CANNOTCONNECT)
            return false;
        swiWaitForVBlank();
    }
    logLine("No association after 10 s");
    return false;
}

// ---- Per-frame work -----------------------------------------------------------------------------------
u8 gTxBuffer[512];

void hostFrame(u32& sendFailures)
{
    const SizePreset& preset = kPresets[gPreset];
    u16 mask = Wifi_MultiplayerGetClientMask();

    // Count frames without a REPLY for each connected client (the REPLY to the previous CMD).
    for (int aid = 1; aid < kMaxAid; aid++) {
        ClientStats& client = gClients[aid];
        if (!(mask & (1 << aid))) {
            client.currentGap = 0;
            continue;
        }
        int savedIrq = enterCriticalSection();
        bool replied = client.repliedThisFrame;
        client.repliedThisFrame = false;
        leaveCriticalSection(savedIrq);
        if (replied) {
            client.currentGap = 0;
        } else {
            client.framesWithoutReply++;
            client.currentGap++;
            if (client.currentGap > client.longestGap)
                client.longestGap = client.currentGap;
        }
    }

    u32 number = gHostSequence + 1;
    writeHeader(gTxBuffer, kMagicCmd, number, 0);
    fillPattern(gTxBuffer, preset.hostBytes, number);
    gHostSequence = number;
    if (Wifi_MultiplayerHostCmdTxFrame(gTxBuffer, preset.hostBytes) != 0)
        sendFailures++;
}

void clientFrame(u32& replyNumber, u32& sendFailures)
{
    const SizePreset& preset = kPresets[gPreset];
    int savedIrq = enterCriticalSection();
    bool gotCmd = gHost.cmdThisFrame;
    gHost.cmdThisFrame = false;
    u32 echo = gHost.newestSequence;
    leaveCriticalSection(savedIrq);
    if (gotCmd) {
        gHost.currentGap = 0;
    } else if (echo != 0) {
        gHost.framesWithoutCmd++;
        gHost.currentGap++;
        if (gHost.currentGap > gHost.longestGap)
            gHost.longestGap = gHost.currentGap;
    }
    replyNumber++;
    writeHeader(gTxBuffer, kMagicReply, replyNumber, echo);
    fillPattern(gTxBuffer, preset.clientBytes, replyNumber);
    if (Wifi_MultiplayerClientReplyTxFrame(gTxBuffer, preset.clientBytes) != 0)
        sendFailures++;
}

void showHost(u32 frames, u32 sendFailures, bool lobbyOpen)
{
    u16 mask = Wifi_MultiplayerGetClientMask();
    printf("\x1b[2;0HHOST  %-20s\n", kPresets[gPreset].name);
    printf("CMDs sent %-7lu fail %-5lu\n", (unsigned long)gHostSequence, (unsigned long)sendFailures);
    printf("Clients %d  mask %04X  lobby %s\n", Wifi_MultiplayerGetNumClients(), mask,
           lobbyOpen ? "open  " : "closed");
    printf("aid  replies  miss  gap bad\n");
    int row = 0;
    for (int aid = 1; aid < kMaxAid && row < 4; aid++) {
        const ClientStats& c = gClients[aid];
        if (c.replies == 0 && !(mask & (1 << aid)))
            continue;
        printf("%2d %8lu %5lu %4lu %3lu\n", aid, (unsigned long)c.replies,
               (unsigned long)c.framesWithoutReply, (unsigned long)c.longestGap,
               (unsigned long)(c.corrupt + c.wrongSize));
        printf("  rtt");
        for (int b = 0; b < kRttBuckets; b++)
            printf(" %lu", (unsigned long)c.rtt[b]);
        printf(" max%lu magic%lu\x1b[K\n", (unsigned long)c.rttMax, (unsigned long)c.badMagic);
        printf("  bad at %lu-%lu, up to %lu bytes\x1b[K\n", (unsigned long)c.badFirstMin,
               (unsigned long)c.badFirstMax, (unsigned long)c.badBytesMax);
        row++;
    }
    printf("\x1b[J");
    (void)frames;
}

void showClient(u32 sendFailures)
{
    printf("\x1b[2;0HCLIENT  %-20s\n", kPresets[gPreset].name);
    printf("Assoc %-14s\n", ASSOCSTATUS_STRINGS[Wifi_AssocStatus()]);
    printf("CMDs got %-7lu newest %-7lu\n", (unsigned long)gHost.cmds,
           (unsigned long)gHost.newestSequence);
    printf("lost %-5lu miss %-5lu gap %-4lu\n", (unsigned long)gHost.lostCmds,
           (unsigned long)gHost.framesWithoutCmd, (unsigned long)gHost.longestGap);
    printf("bad %-5lu data %-5lu txfail %-5lu\n", (unsigned long)(gHost.corrupt + gHost.wrongSize),
           (unsigned long)gHost.dataPackets, (unsigned long)sendFailures);
    printf("\x1b[J");
}

void logHostSummary(u32 seconds, u32 sendFailures)
{
    fprintf(stderr, "[lw] t=%lus host sent=%lu fail=%lu mask=%04X\n", (unsigned long)seconds,
            (unsigned long)gHostSequence, (unsigned long)sendFailures,
            Wifi_MultiplayerGetClientMask());
    for (int aid = 1; aid < kMaxAid; aid++) {
        const ClientStats& c = gClients[aid];
        if (c.replies == 0 && c.framesWithoutReply == 0)
            continue;
        fprintf(stderr, "[lw]   aid %d replies=%lu miss=%lu gap=%lu corrupt=%lu size=%lu rtt=", aid,
                (unsigned long)c.replies, (unsigned long)c.framesWithoutReply,
                (unsigned long)c.longestGap, (unsigned long)c.corrupt, (unsigned long)c.wrongSize);
        for (int b = 0; b < kRttBuckets; b++)
            fprintf(stderr, "%lu%s", (unsigned long)c.rtt[b], b + 1 < kRttBuckets ? "," : "");
        fprintf(stderr, " max=%lu\n", (unsigned long)c.rttMax);
    }
}

void logClientSummary(u32 seconds, u32 sendFailures)
{
    fprintf(stderr,
            "[lw] t=%lus client cmds=%lu newest=%lu lost=%lu miss=%lu gap=%lu corrupt=%lu size=%lu "
            "txfail=%lu assoc=%s\n",
            (unsigned long)seconds, (unsigned long)gHost.cmds, (unsigned long)gHost.newestSequence,
            (unsigned long)gHost.lostCmds, (unsigned long)gHost.framesWithoutCmd,
            (unsigned long)gHost.longestGap, (unsigned long)gHost.corrupt,
            (unsigned long)gHost.wrongSize, (unsigned long)sendFailures,
            ASSOCSTATUS_STRINGS[Wifi_AssocStatus()]);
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
    consoleDebugInit(DebugDevice_NOCASH);
    consoleSelect(&topConsole);
    printf("\x1b[0;0HDuality local wireless (C3a)\n");

    // WIFI_LOCAL_ONLY: no IP stack, no heap for it, DS mode on a DSi. It starts in client mode.
    if (!Wifi_InitDefault(WIFI_LOCAL_ONLY | WIFI_DS_MODE_ONLY | WIFI_ENABLE_LED)) {
        logLine("Wifi_InitDefault failed");
        while (true)
            swiWaitForVBlank();
        return 0;
    }
    u8 mac[6] = {};
    Wifi_GetData(WIFIGETDATA_MACADDRESS, 6, mac);
    logLine("MAC %02X:%02X:%02X:%02X:%02X:%02X  %s", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
            isDSiMode() ? "DSi" : "DS");

    // Choosing: scan for hosts while the person may press A, B or SELECT. After 3 s plus a delay from
    // the MAC (so two consoles started together don't both host), take what was found.
    Role role = Role::Choosing;
    if (!startScanning())
        role = Role::Failed;
    int autoFrame = 180 + (mac[5] % 64);
    bool forceJoin = false;
    for (int frame = 0; role == Role::Choosing; frame++) {
        swiWaitForVBlank();
        scanKeys();
        u16 down = keysDown();
        Wifi_AccessPoint host;
        int hostIndex = findHost(host);
        printf("\x1b[2;0HPreset (SELECT): %-20s\n", kPresets[gPreset].name);
        printf("A host, B join%s\n", forceJoin ? " (waiting)" : "");
        printf("Hosts seen: %s     \n", hostIndex >= 0 ? "yes" : "no");
        if (!forceJoin)
            printf("Auto in %d frames   \n", autoFrame > frame ? autoFrame - frame : 0);
        if (down & KEY_SELECT) {
            gPreset = (gPreset + 1) % kPresetCount;
            // The client size is set with the mode: set it again.
            if (!startScanning())
                role = Role::Failed;
        }
        if (down & KEY_START)
            return 0;
        if (down & KEY_A) {
            role = startHost() ? Role::Host : Role::Failed;
        } else if ((down & KEY_B) || forceJoin || frame >= autoFrame) {
            if (down & KEY_B)
                forceJoin = true;
            if (hostIndex >= 0)
                role = joinHost(host) ? Role::Client : Role::Failed;
            else if (!forceJoin)
                role = startHost() ? Role::Host : Role::Failed;
        }
    }
    printf("\x1b[2;0H\x1b[J");

    bool lobbyOpen = true;
    u32 frames = 0;
    u32 sendFailures = 0;
    u32 replyNumber = 0;
    while (true) {
        swiWaitForVBlank();
        scanKeys();
        u16 down = keysDown();
        if (down & KEY_START)
            break;
        if (down & KEY_Y) {
            clearCounters();
            sendFailures = 0;
            logLine("Counters cleared");
        }
        frames++;
        if (role == Role::Host) {
            if (down & KEY_X) {
                lobbyOpen = !lobbyOpen;
                Wifi_MultiplayerAllowNewClients(lobbyOpen);
                logLine("Lobby %s", lobbyOpen ? "open" : "closed");
            }
            hostFrame(sendFailures);
            printBadSample();
            showHost(frames, sendFailures, lobbyOpen);
            if (frames % 60 == 0)
                logHostSummary(frames / 60, sendFailures);
        } else if (role == Role::Client) {
            clientFrame(replyNumber, sendFailures);
            showClient(sendFailures);
            if (frames % 60 == 0)
                logClientSummary(frames / 60, sendFailures);
        } else {
            printf("\x1b[2;0HFailed: see the log below.\n");
        }
    }
    return 0;
}
