// Local wireless probe (C3a step 1, docs/console-plan.md): raw libnds, no engine.
//
// One console hosts, the other joins, over dswifi's local multiplayer mode (no access point). The
// host sends one CMD packet per frame; the client answers each with a REPLY that echoes the newest
// CMD number it has seen. Each side counts what lockstep needs to know: round trips in frames, lost
// packets, the longest run of frames without a packet, and damaged packets (every byte past the
// header follows a pattern the receiver checks).
//
// No buttons: the console that finds no host within about 3 s hosts. Once a client joins, the host
// runs two phases of 30 s, then ends the test:
//   1. 128-byte packets both ways (what lockstep's inputs need),
//   2. the largest sizes dswifi takes, 276 host to client and 227 client to host.
// The mode is started with the largest sizes; phase 1 sends shorter packets within it. Each packet's
// header carries its sender's counts, so one console's log holds both sides.
//
// Reporting (as hardware_probes/power_button does): every result is a numbered line, kept in RAM and
// appended to sd:/local_wireless.txt; the previous run's file comes back as "prev| " lines. After the
// test the probe restarts Wi-Fi in DSi mode (local play needs DS mode; the PC's hotspot needs DSi mode),
// joins the saved network and answers "get N" on UDP port 21102 (listen.py in this folder).

#include <nds.h>
#include <dswifi9.h>
#include <fat.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {

constexpr u32 kGameId = 0x44554C41; // "DULA"; clients join only hosts with this ID
constexpr u32 kMagicCmd = 0x434D4421;
constexpr u32 kMagicReply = 0x52504C59;
constexpr int kMaxAid = 16; // association IDs 1..15; index 0 unused
constexpr int kMaxClients = 3;
constexpr int kModeHostBytes = 276;   // dswifi's largest: a CMD of 277 or a REPLY of 228 is refused
constexpr int kModeClientBytes = 227;
constexpr u32 kPhaseFrames = 1800;    // 30 s
constexpr int kReportPort = 21102;

struct Phase {
    const char* name;
    int hostBytes;
    int clientBytes;
};
// Index 0 is "waiting for a client"; the last is "done".
constexpr Phase kPhases[] = {
    {"waiting", 64, 64},
    {"128/128", 128, 128},
    {"276/227", kModeHostBytes, kModeClientBytes},
    {"done", 64, 64},
};
constexpr u32 kPhaseDone = 3;

// ---- Packets ----------------------------------------------------------------------------------------
// Header: ten u32 words. The counts are the sender's own, for the phase in `phase`.
struct Header {
    u32 magic;
    u32 number;
    u32 echo;        // client: newest CMD number seen; host: 0
    u32 phase;
    u32 received;    // packets received from the other side, intact or not
    u32 missed;      // host: frames without a REPLY; client: CMD numbers never seen
    u32 damaged;
    u32 longestGap;  // frames
    u32 rttOneFrame; // host: REPLYs that echoed the CMD sent one frame before
    u32 rttMax;
};
constexpr int kHeaderBytes = sizeof(Header);
static_assert(kHeaderBytes == 40, "header layout");

// Byte i of packet n is (n * 7 + i) & 0xFF: a stale, mixed-up or damaged packet fails.
void fillPattern(u8* packet, int bytes, u32 number)
{
    for (int i = kHeaderBytes; i < bytes; i++)
        packet[i] = u8(number * 7 + u32(i));
}

// Byte b at offset i came from a packet whose number's low byte is (b - i) * 183 (7's inverse mod 256).
u8 impliedNumber(u8 byte, int index)
{
    return u8((u32(byte) - u32(index)) * 183u);
}

// ---- Counts, per phase ------------------------------------------------------------------------------
// Written by the packet handlers, which run in an interrupt: they only copy and count.
struct Counts {
    u32 received;
    u32 damaged;
    u32 wrongLength;
    u32 missed;
    u32 currentGap;
    u32 longestGap;
    u32 rtt[8]; // 0..6 frames, then "7 or more" (host only)
    u32 rttMax;
    u32 badFirstMin = 0xFFFF; // offset of the first wrong byte, over all damaged packets
    u32 badFirstMax;
    u32 badBytesMax;
    bool sampleTaken; // the first damaged packet, copied whole for the main loop to describe
    int sampleLength;
    u8 sample[300];
};

volatile u32 gHostNumber;  // host: number of the newest CMD sent
volatile u32 gHostPhase;   // host: the phase it runs; client: the phase the newest CMD said
volatile u32 gNewestCmd;   // client
volatile bool gGotPacket;  // a packet arrived since the main loop last looked
volatile u32 gCountingPhase; // the phase the main loop counts; gPeer keeps only headers of it
Counts gCounts;            // this console's, for the current phase
Header gPeer;              // the other side's latest header (its counts)
u8 gRx[512];

void checkPacket(int length, u32 magic, int expectedLength)
{
    Counts& c = gCounts;
    c.received++;
    gGotPacket = true;
    Header h;
    memcpy(&h, gRx, sizeof h);
    if (length != expectedLength)
        c.wrongLength++;
    bool damaged = h.magic != magic;
    int wrong = 0;
    for (int i = kHeaderBytes; i < length; i++) {
        if (gRx[i] == u8(h.number * 7 + u32(i)))
            continue;
        if (wrong++ == 0) {
            if (u32(i) < c.badFirstMin) c.badFirstMin = u32(i);
            if (u32(i) > c.badFirstMax) c.badFirstMax = u32(i);
        }
    }
    if (wrong > 0)
        damaged = true;
    if (u32(wrong) > c.badBytesMax)
        c.badBytesMax = u32(wrong);
    if (damaged) {
        c.damaged++;
        if (!c.sampleTaken && length <= int(sizeof c.sample)) {
            memcpy(c.sample, gRx, length);
            c.sampleLength = length;
            c.sampleTaken = true;
        }
        return;
    }
    if (h.phase == gCountingPhase)
        gPeer = h;
}

void hostPacketHandler(Wifi_MPPacketType type, int aid, int address, int length)
{
    if (type != WIFI_MPTYPE_REPLY || aid <= 0 || aid >= kMaxAid || length > int(sizeof gRx))
        return;
    Wifi_RxRawReadPacket(address, length, gRx);
    u32 phase = gHostPhase;
    checkPacket(length, kMagicReply, kPhases[phase].clientBytes);
    Header h;
    memcpy(&h, gRx, sizeof h);
    if (h.magic != kMagicReply)
        return;
    u32 rtt = gHostNumber - h.echo;
    gCounts.rtt[rtt < 8 ? rtt : 7]++;
    if (rtt > gCounts.rttMax)
        gCounts.rttMax = rtt;
}

void clientPacketHandler(Wifi_MPPacketType type, int address, int length)
{
    if (type != WIFI_MPTYPE_CMD || length > int(sizeof gRx))
        return;
    Wifi_RxRawReadPacket(address, length, gRx);
    Header h;
    memcpy(&h, gRx, sizeof h);
    bool known = h.magic == kMagicCmd && h.phase <= kPhaseDone;
    if (known && h.phase != gHostPhase)
        gHostPhase = h.phase; // the main loop notices, logs the finished phase and clears the counts
    checkPacket(length, kMagicCmd, kPhases[known ? h.phase : 0].hostBytes);
    if (h.magic != kMagicCmd)
        return;
    if (gNewestCmd != 0 && h.number > gNewestCmd + 1)
        gCounts.missed += h.number - gNewestCmd - 1;
    if (h.number > gNewestCmd)
        gNewestCmd = h.number;
}

// ---- Log lines: RAM, the SD card, and the bottom screen ---------------------------------------------
constexpr int kMaxLines = 1024;
constexpr int kLineBytes = 100;
char gLines[kMaxLines][kLineBytes];
int gLineCount;
u32 gRunId;
char gLogPath[40];
char gPrevPath[44];
bool gHaveCard;
PrintConsole topConsole;
PrintConsole bottomConsole;

void keepLine(const char* text)
{
    if (gLineCount < kMaxLines)
        snprintf(gLines[gLineCount++], kLineBytes, "%s", text);
}

void logLine(const char* format, ...) __attribute__((format(printf, 1, 2)));
void logLine(const char* format, ...)
{
    char line[kLineBytes];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    keepLine(line);
    if (gHaveCard) {
        if (FILE* f = fopen(gLogPath, "a")) {
            fprintf(f, "%s\n", line);
            fclose(f);
        }
    }
    consoleSelect(&bottomConsole);
    printf("%s\n", line);
    consoleSelect(&topConsole);
}

void loadPreviousLog()
{
    FILE* f = fopen(gLogPath, "r");
    if (!f) {
        keepLine("prev| (no earlier run on the card)");
        return;
    }
    char text[kLineBytes - 8];
    char line[kLineBytes];
    while (fgets(text, sizeof text, f) && gLineCount < kMaxLines / 2) {
        text[strcspn(text, "\r\n")] = 0;
        snprintf(line, sizeof line, "prev| %s", text);
        keepLine(line);
    }
    fclose(f);
    remove(gPrevPath);
    rename(gLogPath, gPrevPath);
}

// Lets dswifi's thread run while waiting (swiWaitForVBlank halts the CPU and starves it).
void waitForVBlank()
{
    cothread_yield_irq(IRQ_VBLANK);
}

// ---- Summaries --------------------------------------------------------------------------------------
void logPhase(bool host, u32 phase)
{
    Counts& c = gCounts;
    const char* name = kPhases[phase].name;
    logLine("== phase %s, this console (%s):", name, host ? "host" : "client");
    logLine(" got %lu, damaged %lu, wrong length %lu, %s %lu, longest gap %lu", (unsigned long)c.received,
            (unsigned long)c.damaged, (unsigned long)c.wrongLength,
            host ? "frames without REPLY" : "CMDs lost", (unsigned long)c.missed,
            (unsigned long)c.longestGap);
    if (host)
        logLine(" round trips 0..7+ frames: %lu %lu %lu %lu %lu %lu %lu %lu, max %lu",
                (unsigned long)c.rtt[0], (unsigned long)c.rtt[1], (unsigned long)c.rtt[2],
                (unsigned long)c.rtt[3], (unsigned long)c.rtt[4], (unsigned long)c.rtt[5],
                (unsigned long)c.rtt[6], (unsigned long)c.rtt[7], (unsigned long)c.rttMax);
    if (c.damaged)
        logLine(" damage starts at offset %lu..%lu, up to %lu wrong bytes", (unsigned long)c.badFirstMin,
                (unsigned long)c.badFirstMax, (unsigned long)c.badBytesMax);
    if (c.sampleTaken) {
        Header h;
        memcpy(&h, c.sample, sizeof h);
        int first = -1, wrong = 0;
        for (int i = kHeaderBytes; i < c.sampleLength; i++)
            if (c.sample[i] != u8(h.number * 7 + u32(i))) {
                if (first < 0)
                    first = i;
                wrong++;
            }
        logLine(" first damaged: len %d magic %08lX num %lu, %d wrong from %d", c.sampleLength,
                (unsigned long)h.magic, (unsigned long)h.number, wrong, first);
        if (first >= 0)
            logLine("  got %02X want %02X (byte of num ..%02X); last byte from num ..%02X",
                    c.sample[first], u8(h.number * 7 + u32(first)), impliedNumber(c.sample[first], first),
                    impliedNumber(c.sample[c.sampleLength - 1], c.sampleLength - 1));
    }
    const Header& p = gPeer;
    logLine("== phase %s, the other console (%s), its last intact report:", name,
            host ? "client" : "host");
    logLine(" got %lu, damaged %lu, %s %lu, longest gap %lu", (unsigned long)p.received,
            (unsigned long)p.damaged, host ? "CMDs lost" : "frames without REPLY", (unsigned long)p.missed,
            (unsigned long)p.longestGap);
    if (!host)
        logLine(" round trips of one frame %lu, max %lu", (unsigned long)p.rttOneFrame,
                (unsigned long)p.rttMax);
}

void resetCounts()
{
    int saved = enterCriticalSection();
    gCounts = Counts{};
    gPeer = Header{};
    leaveCriticalSection(saved);
}

// Counts a frame without a packet (called once a frame while the link runs). Returns whether one came.
bool countFrame(bool host)
{
    int saved = enterCriticalSection();
    bool got = gGotPacket;
    gGotPacket = false;
    leaveCriticalSection(saved);
    Counts& c = gCounts;
    if (got) {
        c.currentGap = 0;
        return true;
    }
    if (host)
        c.missed++;
    c.currentGap++;
    if (c.currentGap > c.longestGap)
        c.longestGap = c.currentGap;
    return false;
}

void fillHeader(u8* packet, u32 magic, u32 number, u32 echo, u32 phase)
{
    const Counts& c = gCounts;
    Header h{magic,    number,       echo,         phase,     c.received,
             c.missed, c.damaged,    c.longestGap, c.rtt[1],  c.rttMax};
    memcpy(packet, &h, sizeof h);
}

// ---- Roles ------------------------------------------------------------------------------------------
bool waitForMode(const char* what)
{
    for (int frame = 0; frame < 300; frame++) {
        if (Wifi_LibraryModeReady())
            return true;
        waitForVBlank();
    }
    logLine("%s: mode not ready after 5 s", what);
    return false;
}

bool startHost()
{
    int result = Wifi_MultiplayerHostMode(kMaxClients, kModeHostBytes, kModeClientBytes);
    logLine("HostMode(%d, %d, %d) -> %d", kMaxClients, kModeHostBytes, kModeClientBytes, result);
    if (result != 0 || !waitForMode("host"))
        return false;
    Wifi_MultiplayerFromClientSetPacketHandler(hostPacketHandler);
    Wifi_SetChannel(6);
    Wifi_MultiplayerAllowNewClients(true);
    result = Wifi_BeaconStart("duality-lw-probe", kGameId);
    logLine("BeaconStart -> %d; hosting on channel 6", result);
    return result == 0;
}

bool startScanning()
{
    int result = Wifi_MultiplayerClientMode(kModeClientBytes);
    logLine("ClientMode(%d) -> %d", kModeClientBytes, result);
    if (result != 0 || !waitForMode("client"))
        return false;
    Wifi_MultiplayerFromHostSetPacketHandler(clientPacketHandler);
    Wifi_ScanModeFilter(WSCAN_LIST_NDS_HOSTS);
    Wifi_ScanMode();
    return true;
}

bool findHost(Wifi_AccessPoint& found)
{
    int count = Wifi_GetNumAP();
    for (int i = 0; i < count; i++) {
        Wifi_AccessPoint ap;
        if (Wifi_GetAPData(i, &ap) != WIFI_RETURN_OK)
            continue;
        if ((ap.flags & WFLAG_APDATA_NINTENDO_TAG) && ap.nintendo.game_id == kGameId &&
            ap.nintendo.allows_connections) {
            found = ap;
            return true;
        }
    }
    return false;
}

bool joinHost(const Wifi_AccessPoint& ap)
{
    logLine("joining %.16s on channel %d", ap.ssid, ap.channel);
    Wifi_AccessPoint target = ap;
    if (Wifi_ConnectOpenAP(&target) != 0) {
        logLine("ConnectOpenAP failed");
        return false;
    }
    int last = -1;
    for (int frame = 0; frame < 600; frame++) {
        int status = Wifi_AssocStatus();
        if (status != last) {
            logLine(" %s at frame %d", ASSOCSTATUS_STRINGS[status], frame);
            last = status;
        }
        if (status == ASSOCSTATUS_ASSOCIATED)
            return true;
        if (status == ASSOCSTATUS_CANNOTCONNECT)
            return false;
        waitForVBlank();
    }
    logLine("no association after 10 s");
    return false;
}

// ---- The test ---------------------------------------------------------------------------------------
u8 gTx[512];

void runHost()
{
    u32 phase = 0;
    u32 phaseFrame = 0;
    u32 doneFrames = 0;
    u32 sendFailures = 0;
    gHostPhase = 0;
    while (true) {
        waitForVBlank();
        u16 mask = Wifi_MultiplayerGetClientMask();
        bool clientThere = (mask & ~1u) != 0;
        if (phase == 0 && clientThere) {
            logLine("client joined (mask %04X); phase 128/128 starts", mask);
            Wifi_MultiplayerAllowNewClients(false);
            resetCounts();
            phase = 1;
            phaseFrame = 0;
            gHostPhase = phase;
            gCountingPhase = phase;
        } else if (phase != 0 && phase < kPhaseDone) {
            if (!clientThere) {
                logPhase(true, phase);
                logLine("the client left during phase %s", kPhases[phase].name);
                return;
            }
            countFrame(true);
            if (++phaseFrame == kPhaseFrames) {
                logPhase(true, phase);
                logLine(" CMD sends refused by dswifi: %lu", (unsigned long)sendFailures);
                sendFailures = 0;
                resetCounts();
                phase++;
                phaseFrame = 0;
                gHostPhase = phase;
                gCountingPhase = phase;
                if (phase < kPhaseDone)
                    logLine("phase %s starts", kPhases[phase].name);
            }
        } else if (phase == kPhaseDone && ++doneFrames > 60) {
            return; // the client has had a second of "done"
        }
        const Phase& p = kPhases[phase];
        u32 number = gHostNumber + 1;
        fillHeader(gTx, kMagicCmd, number, 0, phase);
        fillPattern(gTx, p.hostBytes, number);
        gHostNumber = number;
        if (Wifi_MultiplayerHostCmdTxFrame(gTx, p.hostBytes) != 0)
            sendFailures++;
        printf("\x1b[2;0HHOST  phase %-8s frame %4lu\n", p.name, (unsigned long)phaseFrame);
        printf("REPLYs %-6lu damaged %-5lu gap %-3lu\n", (unsigned long)gCounts.received,
               (unsigned long)gCounts.damaged, (unsigned long)gCounts.longestGap);
    }
}

void runClient()
{
    u32 phase = 0;
    u32 replyNumber = 0;
    u32 silentFrames = 0;
    resetCounts();
    gHostPhase = 0;
    while (true) {
        waitForVBlank();
        u32 hostPhase = gHostPhase;
        if (hostPhase != phase) {
            if (phase >= 1 && phase < kPhaseDone)
                logPhase(false, phase);
            resetCounts();
            phase = hostPhase;
            gCountingPhase = phase;
            if (phase == kPhaseDone)
                return;
            logLine("phase %s starts", kPhases[phase].name);
        }
        bool got = countFrame(false);
        silentFrames = got ? 0 : silentFrames + 1;
        if (silentFrames > 300) {
            if (phase >= 1)
                logPhase(false, phase);
            logLine("no CMD for 5 s during phase %s: the host is gone", kPhases[phase].name);
            return;
        }
        const Phase& p = kPhases[phase];
        replyNumber++;
        fillHeader(gTx, kMagicReply, replyNumber, gNewestCmd, phase);
        fillPattern(gTx, p.clientBytes, replyNumber);
        Wifi_MultiplayerClientReplyTxFrame(gTx, p.clientBytes);
        printf("\x1b[2;0HCLIENT  phase %-8s\n", p.name);
        printf("CMDs %-6lu damaged %-5lu lost %-5lu\n", (unsigned long)gCounts.received,
               (unsigned long)gCounts.damaged, (unsigned long)gCounts.missed);
    }
}

// ---- Reporting --------------------------------------------------------------------------------------
// Answers each "get N" with "run <id> <count>\n" and lines N onward, as many as fit one packet.
void serveLines(int sock)
{
    char request[32];
    sockaddr_in from;
    socklen_t fromLength = sizeof from;
    int got;
    while ((got = recvfrom(sock, request, sizeof request - 1, 0, (sockaddr*)&from, &fromLength)) > 0) {
        request[got] = 0;
        int next = 0;
        if (sscanf(request, "get %d", &next) != 1 || next < 0)
            continue;
        static char packet[1400];
        int length = snprintf(packet, sizeof packet, "run %lu %d\n", (unsigned long)gRunId, gLineCount);
        for (int i = next; i < gLineCount; i++) {
            int need = snprintf(nullptr, 0, "%d %s\n", i, gLines[i]);
            if (length + need >= int(sizeof packet))
                break;
            length += snprintf(packet + length, sizeof packet - length, "%d %s\n", i, gLines[i]);
        }
        sendto(sock, packet, length, 0, (sockaddr*)&from, fromLength);
        fromLength = sizeof from;
    }
}

[[noreturn]] void report()
{
    logLine("test over; restarting Wi-Fi to report");
    Wifi_DisableWifi();
    for (int i = 0; i < 3; i++)
        waitForVBlank();
    logLine("Wifi_Deinit -> %d", Wifi_Deinit() ? 1 : 0);
    bool started = Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY);
    logLine("Wifi_InitDefault(DSi mode) -> %d", started ? 1 : 0);
    if (started)
        Wifi_AutoConnect();
    int sock = -1;
    for (u32 frame = 0;; frame++) {
        waitForVBlank();
        int status = started ? Wifi_AssocStatus() : int(ASSOCSTATUS_CANNOTCONNECT);
        if (sock < 0 && frame % 30 == 0)
            printf("\x1b[2;0HREPORT  Wi-Fi: %-16s %lus\x1b[K\n", ASSOCSTATUS_STRINGS[status],
                   (unsigned long)(frame / 60));
        if (sock < 0 && status == ASSOCSTATUS_ASSOCIATED) {
            sock = socket(AF_INET, SOCK_DGRAM, 0);
            sockaddr_in address = {};
            address.sin_family = AF_INET;
            address.sin_port = htons(kReportPort);
            bind(sock, (sockaddr*)&address, sizeof address);
            int on = 1;
            ioctl(sock, FIONBIO, &on);
            u32 ip = Wifi_GetIP();
            logLine("Wi-Fi joined after %lu s, %lu.%lu.%lu.%lu; serving lines on UDP %d",
                    (unsigned long)(frame / 60), (unsigned long)(ip & 255), (unsigned long)((ip >> 8) & 255),
                    (unsigned long)((ip >> 16) & 255), (unsigned long)(ip >> 24), kReportPort);
            printf("\x1b[2;0HREPORT  serving %d lines\x1b[K\n", gLineCount);
        }
        if (sock >= 0)
            serveLines(sock);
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
    printf("\x1b[0;0HDuality local wireless (C3a)\n");

    gHaveCard = fatInitDefault();
    const char* root = isDSiMode() ? "sd:/" : "fat:/";
    snprintf(gLogPath, sizeof gLogPath, "%slocal_wireless.txt", root);
    snprintf(gPrevPath, sizeof gPrevPath, "%slocal_wireless_prev.txt", root);
    if (gHaveCard)
        loadPreviousLog();
    gRunId = REG_VCOUNT ^ (u32(time(nullptr)) << 8);

    // WIFI_LOCAL_ONLY: no IP stack, DS mode on a DSi. It starts in client mode.
    if (!Wifi_InitDefault(WIFI_LOCAL_ONLY | WIFI_DS_MODE_ONLY | WIFI_ENABLE_LED)) {
        logLine("Wifi_InitDefault(local) failed");
        report();
    }
    u8 mac[6] = {};
    Wifi_GetData(WIFIGETDATA_MACADDRESS, 6, mac);
    logLine("new run: MAC ..%02X:%02X, %s mode, card %s", mac[4], mac[5], isDSiMode() ? "DSi" : "DS",
            gHaveCard ? "yes" : "no");

    // Scan for about 3 s (plus a delay from the MAC, so two consoles started together don't both
    // host). A host found: join it. None: host.
    bool isHost = false;
    bool linked = false;
    if (startScanning()) {
        int autoFrame = 180 + (mac[5] % 64);
        Wifi_AccessPoint host;
        bool found = false;
        for (int frame = 0; frame < autoFrame && !found; frame++) {
            waitForVBlank();
            found = findHost(host);
            printf("\x1b[2;0HLooking for a host: %d \n", autoFrame - frame);
        }
        if (found) {
            linked = joinHost(host);
        } else {
            isHost = true;
            linked = startHost();
        }
    }
    printf("\x1b[2;0H\x1b[J");
    if (linked) {
        if (isHost)
            runHost();
        else
            runClient();
    }
    report();
}
