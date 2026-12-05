// dlrun: the receiver (steps R1-R2 of docs/remote-run.html). Start it once from TWiLight Menu++.
//
// Joins the access point saved in the DSi's Wi-Fi settings, answers the PC's Find, and saves a
// build the PC sends (tools/dlsend, later the editor) as sd:/duality/run.nds. Messages are in
// link/protocol.h. It writes only to sd:/duality/ on the SD card, never to NAND.
//
// A build is saved in three moves so a battery dying at any instant leaves a whole build behind:
//   1. receive into run.nds.part, then read it back and check its CRC-32;
//   2. rename run.nds to run.nds.old, and run.nds.part to run.nds;
//   3. delete run.nds.old.
// At start, a run.nds.old with no run.nds means step 2 was cut short: it is renamed back.
// (FAT can't rename over an existing file, so the swap needs the .old step.)
//
// A saved build then starts by itself, through the loader TWiLight left in RAM (resident_loader.h).
//
// Top screen: status. Bottom screen: events, scrolling. START quits, SELECT starts run.nds.

#include <nds.h>
#include <dswifi9.h>
#include <fat.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <unistd.h>

#include "duality/core/hash.h"
#include "link/protocol.h"
#include "resident_loader.h"

namespace {

PrintConsole topConsole;
PrintConsole bottomConsole;

constexpr int HEADER_TIMEOUT_SECONDS = 5; // from connecting to a complete RomHeader
constexpr int DATA_TIMEOUT_SECONDS = 10;  // with no byte arriving, mid-transfer
constexpr u32 WRITE_BUFFER_BYTES = 32 * 1024;

alignas(32) u8 writeBuffer[WRITE_BUFFER_BYTES];

struct ReceiverState
{
    u32 pairingCode = 0;
    char ownerName[11] = {};
    char macText[13] = {};
    char lastResult[33] = "none yet";
    u32 buildsReceived = 0;
    bool startRunNds = false; // set when a build was saved; the main loop then starts it
};

void logLine(const char *format, ...) __attribute__((format(printf, 1, 2)));
void logLine(const char *format, ...)
{
    consoleSelect(&bottomConsole);
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    printf("\n");
    consoleSelect(&topConsole);
}

[[noreturn]] void stopWith(const char *message)
{
    logLine("%s", message);
    logLine("Power off, or START to quit.");
    for (;;)
    {
        cothread_yield_irq(IRQ_VBLANK);
        scanKeys();
        if (keysDown() & KEY_START)
            exit(0);
    }
}

bool fileExists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}

void setNonBlocking(int socketId)
{
    unsigned long on = 1;
    ioctl(socketId, FIONBIO, &on);
}

// ---- SD card ----------------------------------------------------------------------------------

void recoverInterruptedSwap()
{
    if (!fileExists(remote::ROM_PATH) && fileExists(remote::OLD_PATH))
    {
        rename(remote::OLD_PATH, remote::ROM_PATH);
        logLine("Restored run.nds from an interrupted swap.");
    }
}

// The code is made once and kept on the SD card, so the PC is paired once per DSi.
u32 loadOrMakePairingCode()
{
    if (FILE *file = fopen(remote::PAIRING_PATH, "r"))
    {
        unsigned code = 0;
        int read = fscanf(file, "%u", &code);
        fclose(file);
        if (read == 1 && code >= 1000 && code <= 9999)
            return code;
    }
    srand(u32(time(nullptr)) ^ (u32(REG_VCOUNT) << 16) ^ TIMER0_DATA);
    u32 code = 1000 + u32(rand()) % 9000;
    if (FILE *file = fopen(remote::PAIRING_PATH, "w"))
    {
        fprintf(file, "%lu\n", static_cast<unsigned long>(code));
        fclose(file);
    }
    else
    {
        logLine("Can't save the pairing code.");
    }
    return code;
}

u32 crcOfFile(const char *path, u32 expectedSize, bool &sizeMatches)
{
    sizeMatches = false;
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    u32 crc = 0, total = 0;
    for (;;)
    {
        size_t got = fread(writeBuffer, 1, sizeof writeBuffer, file);
        if (got == 0)
            break;
        crc = core::crc32(writeBuffer, u32(got), crc);
        total += u32(got);
    }
    fclose(file);
    sizeMatches = total == expectedSize;
    return crc;
}

// ---- Sockets ----------------------------------------------------------------------------------

// recv with a deadline. The socket is non-blocking: when nothing has arrived, yield so the Wi-Fi
// library's thread (lwIP, a cooperative thread on this CPU) can run and take in packets.
bool receiveExactly(int socketId, void *destination, u32 size, int timeoutSeconds)
{
    u8 *bytes = static_cast<u8 *>(destination);
    u32 have = 0;
    time_t deadline = time(nullptr) + timeoutSeconds;
    while (have < size)
    {
        int got = recv(socketId, bytes + have, size - have, 0);
        if (got > 0)
        {
            have += u32(got);
            deadline = time(nullptr) + timeoutSeconds;
            continue;
        }
        if (got == 0 || (errno != EWOULDBLOCK && errno != EAGAIN))
            return false; // closed by the PC, or a network error
        if (time(nullptr) > deadline)
            return false;
        cothread_yield();
    }
    return true;
}

void sendText(int socketId, const char *text)
{
    u32 length = u32(strlen(text)), sent = 0;
    time_t deadline = time(nullptr) + 2;
    while (sent < length && time(nullptr) <= deadline)
    {
        int put = send(socketId, text + sent, length - sent, 0);
        if (put > 0)
            sent += u32(put);
        else
            cothread_yield();
    }
}

void showProgress(u32 have, u32 size)
{
    printf("\x1b[13;0HReceiving %6lu / %6lu KB  ", static_cast<unsigned long>(have / 1024),
           static_cast<unsigned long>(size / 1024));
}

// One Rom message on a connected socket. Returns the text for the top screen.
const char *receiveRom(int client, ReceiverState &state)
{
    remote::RomHeader header;
    if (!receiveExactly(client, &header, sizeof header, HEADER_TIMEOUT_SECONDS))
        return "no header";
    if (header.magic != remote::ROM_MAGIC)
    {
        sendText(client, "error not a duality link\n");
        return "not a duality link";
    }
    if (header.version != remote::LINK_VERSION)
    {
        sendText(client, "error link version differs; update dlrun.nds\n");
        return "link version differs";
    }
    if (header.pairingCode != state.pairingCode)
    {
        sendText(client, "error wrong pairing code\n");
        return "wrong pairing code";
    }
    if (header.size == 0 || header.size > remote::MAX_ROM_BYTES)
    {
        sendText(client, "error size out of range\n");
        return "size out of range";
    }
    FILE *part = fopen(remote::PART_PATH, "wb");
    if (!part)
    {
        sendText(client, "error can't write the SD card\n");
        return "can't write the SD card";
    }
    sendText(client, "go\n");
    logLine("Receiving %lu KB...", static_cast<unsigned long>(header.size / 1024));

    u32 have = 0, crc = 0;
    bool written = true;
    while (have < header.size)
    {
        u32 chunk = header.size - have;
        if (chunk > WRITE_BUFFER_BYTES)
            chunk = WRITE_BUFFER_BYTES;
        if (!receiveExactly(client, writeBuffer, chunk, DATA_TIMEOUT_SECONDS))
            break;
        crc = core::crc32(writeBuffer, chunk, crc);
        if (fwrite(writeBuffer, 1, chunk, part) != chunk)
        {
            written = false;
            break;
        }
        have += chunk;
        showProgress(have, header.size);
    }
    if (fclose(part) != 0)
        written = false;

    const char *failure = nullptr;
    if (have < header.size)
        failure = written ? "transfer cut off" : "SD card full or failing";
    else if (crc != header.crc32)
        failure = "checksum differs (network)";
    else
    {
        bool sizeMatches = false;
        u32 crcOnCard = crcOfFile(remote::PART_PATH, header.size, sizeMatches);
        if (!sizeMatches || crcOnCard != header.crc32)
            failure = "checksum differs (SD card)";
    }
    if (failure)
    {
        remove(remote::PART_PATH);
        char reply[64];
        snprintf(reply, sizeof reply, "error %s\n", failure);
        sendText(client, reply);
        return failure;
    }

    // The swap (see the top of this file).
    remove(remote::OLD_PATH);
    bool hadRom = fileExists(remote::ROM_PATH);
    if ((hadRom && rename(remote::ROM_PATH, remote::OLD_PATH) != 0) ||
        rename(remote::PART_PATH, remote::ROM_PATH) != 0)
    {
        sendText(client, "error can't rename on the SD card\n");
        return "rename failed";
    }
    remove(remote::OLD_PATH);
    sendText(client, "ok\n");
    state.buildsReceived++;
    logLine("Saved run.nds, CRC %08lX.", static_cast<unsigned long>(crc));
    state.startRunNds = true;
    return "saved run.nds";
}

struct Sockets
{
    int udp = -1;
    int tcpListen = -1;
};

bool openSockets(Sockets &sockets)
{
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;

    sockets.udp = socket(AF_INET, SOCK_DGRAM, 0);
    address.sin_port = htons(remote::LINK_UDP_PORT);
    if (sockets.udp < 0 || bind(sockets.udp, reinterpret_cast<sockaddr *>(&address), sizeof address) < 0)
        return false;
    // Without SO_BROADCAST this lwIP build drops broadcast datagrams for the socket, so the PC's
    // Find (sent to 192.168.137.255) would never arrive; only a Find sent to our address would.
    int yes = 1;
    setsockopt(sockets.udp, SOL_SOCKET, SO_BROADCAST, &yes, sizeof yes);
    setNonBlocking(sockets.udp);

    sockets.tcpListen = socket(AF_INET, SOCK_STREAM, 0);
    address.sin_port = htons(remote::LINK_TCP_PORT);
    if (sockets.tcpListen < 0 ||
        bind(sockets.tcpListen, reinterpret_cast<sockaddr *>(&address), sizeof address) < 0 ||
        listen(sockets.tcpListen, 1) < 0)
        return false;
    setNonBlocking(sockets.tcpListen);
    return true;
}

void answerFind(const Sockets &sockets, const ReceiverState &state)
{
    char buffer[64];
    sockaddr_in from;
    socklen_t fromLength = sizeof from;
    int received = recvfrom(sockets.udp, buffer, sizeof buffer - 1, 0,
                            reinterpret_cast<sockaddr *>(&from), &fromLength);
    if (received <= 0)
        return;
    buffer[received] = 0;
    if (strncmp(buffer, remote::FIND_PREFIX, sizeof remote::FIND_PREFIX - 1) != 0)
        return;
    char hello[64];
    int length = snprintf(hello, sizeof hello, "%s %lu %s %s", remote::HELLO_PREFIX,
                          static_cast<unsigned long>(remote::LINK_VERSION), state.macText,
                          state.ownerName);
    sendto(sockets.udp, hello, length, 0, reinterpret_cast<sockaddr *>(&from), fromLength);
}

void serveRom(const Sockets &sockets, ReceiverState &state)
{
    int client = accept(sockets.tcpListen, nullptr, nullptr);
    if (client < 0)
        return;
    setNonBlocking(client);
    const char *result = receiveRom(client, state);
    closesocket(client);
    snprintf(state.lastResult, sizeof state.lastResult, "%s", result);
    printf("\x1b[13;0H%-32s", "");
    logLine("Build: %s", result);
}

void readOwnerName(ReceiverState &state)
{
    u32 length = PersonalData->nameLen;
    if (length > 10)
        length = 10;
    for (u32 i = 0; i < length; i++)
    {
        s16 character = PersonalData->name[i];
        state.ownerName[i] = (character > ' ' && character < 127) ? char(character) : '?';
    }
    state.ownerName[length] = 0;
    if (length == 0)
        strcpy(state.ownerName, "DSi");
}

// The loader's RAM lies under the ARM9's DTCM (0x02FF4000, 16 KB): the ARM9's own writes go to the
// DTCM, but the ARM7 and DMA write the RAM itself. A watch for R3, where every debug build keeps
// this loader: logs the first stage after which the RAM differs from the copy kept at start, and
// again whenever the number of changed words grows. (None seen so far.)
void noteLoaderDamage(const char *stage)
{
    static u32 changedSoFar = 0;
    remote::LoaderDamageReport damage = remote::compareWithKeptLoader();
    if (damage.changedWords <= changedSoFar)
        return;
    changedSoFar = damage.changedWords;
    logLine("Loader RAM hit (%s):", stage);
    logLine(" %lu words, +%lX..+%lX", static_cast<unsigned long>(damage.changedWords),
            static_cast<unsigned long>(damage.firstChanged),
            static_cast<unsigned long>(damage.lastChanged));
}

// What TWiLight left in RAM, on the bottom screen. Reads only.
void logResidentLoader()
{
    remote::ResidentLoaderReport report = remote::inspectResidentLoader();
    logLine("Loader: %s", report.problem ? report.problem : "ready");
    if (!report.stubFound)
        return;
    // Every line fits the 32 columns, so nothing wraps.
    logLine(" stub (%s layout):", report.stubLayout);
    logLine(" %08lX %08lX", static_cast<unsigned long>(report.stubWords[0]),
            static_cast<unsigned long>(report.stubWords[1]));
    logLine(" %08lX %08lX", static_cast<unsigned long>(report.stubWords[2]),
            static_cast<unsigned long>(report.stubWords[3]));
    logLine(" loader +%lu, %lu bytes", static_cast<unsigned long>(report.loaderOffset),
            static_cast<unsigned long>(report.loaderSize));
    if (report.loaderOffset == 0)
        return;
    for (int row = 0; row < 9; row += 3)
        logLine(" %08lX %08lX %08lX", static_cast<unsigned long>(report.header[row]),
                static_cast<unsigned long>(report.header[row + 1]),
                static_cast<unsigned long>(report.header[row + 2]));
    if (report.twilightMismatch)
    {
        logLine(" fails: %s", report.twilightMismatch);
        logLine(" at dldiOffset: %08lX %08lX", static_cast<unsigned long>(report.atDldiOffset[0]),
                static_cast<unsigned long>(report.atDldiOffset[1]));
    }
    if (report.loaderLayout[0] == 0)
        return;
    logLine(" header: %s layout", report.loaderLayout);
    if (report.fileCluster >= 0x0FFFFFF0)
        logLine(" quit goes to: sd:/BOOT.NDS");
    else
        logLine(" quit goes to: cluster %lu", static_cast<unsigned long>(report.fileCluster));
    u32 runCluster = remote::firstClusterOf(remote::ROM_PATH);
    if (runCluster == 0)
        logLine(" run.nds: none yet");
    else
        logLine(" run.nds: cluster %lu", static_cast<unsigned long>(runCluster));
}

} // namespace

int main()
{
    // A crash shows the registers (pc = the crashing instruction), not only "data abort".
    defaultExceptionHandler();
    // First of all, before the SD card or Wi-Fi can touch it (see noteLoaderDamage).
    bool loaderKept = remote::keepResidentLoader();

    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&topConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    consoleInit(&bottomConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);
    consoleSelect(&topConsole);
    logLine(loaderKept ? "Loader kept at start." : "No loader kept at start.");
    noteLoaderDamage("screens");

    if (!fatInitDefault())
        stopWith("No SD card (fatInitDefault failed).");
    noteLoaderDamage("SD init");
    mkdir(remote::DIRECTORY, 0777);
    recoverInterruptedSwap();
    noteLoaderDamage("SD files");
    logResidentLoader();

    ReceiverState state;
    state.pairingCode = loadOrMakePairingCode();
    readOwnerName(state);
    noteLoaderDamage("pairing");

    logLine("Starting Wi-Fi...");
    if (!Wifi_InitDefault(WIFI_ATTEMPT_DSI_MODE | INIT_ONLY))
        stopWith("Wifi_InitDefault failed.");
    noteLoaderDamage("Wi-Fi init");
    Wifi_AutoConnect();
    time_t nextDamageCheck = 0;

    Sockets sockets;
    bool socketsOpen = false;
    int lastStatus = -1;
    time_t retryAt = 0;

    for (;;)
    {
        scanKeys();
        if (keysDown() & KEY_START)
            break;
        if ((keysDown() & KEY_SELECT) && fileExists(remote::ROM_PATH))
            state.startRunNds = true;
        if (state.startRunNds)
            break;

        int status = Wifi_AssocStatus();
        if (status != lastStatus)
        {
            logLine("Wi-Fi: %s", ASSOCSTATUS_STRINGS[status]);
            lastStatus = status;
            if (status == ASSOCSTATUS_CANNOTCONNECT)
                retryAt = time(nullptr) + 5;
        }
        if (status == ASSOCSTATUS_CANNOTCONNECT && time(nullptr) >= retryAt)
        {
            logLine("Trying again.");
            Wifi_AutoConnect();
            lastStatus = -1;
        }
        if (status == ASSOCSTATUS_ASSOCIATED && !socketsOpen)
        {
            // The MAC address reads as zeros until the radio has started: read it now.
            u8 mac[6] = {};
            Wifi_GetData(WIFIGETDATA_MACADDRESS, sizeof mac, mac);
            snprintf(state.macText, sizeof state.macText, "%02x%02x%02x%02x%02x%02x", mac[0],
                     mac[1], mac[2], mac[3], mac[4], mac[5]);
            if (!openSockets(sockets))
                stopWith("Can't open the link's sockets.");
            socketsOpen = true;
            logLine("Waiting for a build.");
        }
        if (socketsOpen)
        {
            answerFind(sockets, state);
            serveRom(sockets, state);
        }
        if (time(nullptr) >= nextDamageCheck)
        {
            noteLoaderDamage(status == ASSOCSTATUS_ASSOCIATED ? "connected" : "joining");
            nextDamageCheck = time(nullptr) + 1;
        }

        // Wifi_GetIP, not Wifi_GetIPInfo: that one writes through all four pointers unchecked,
        // so nullptr arguments write to address 0 (a data abort).
        in_addr ip = {Wifi_GetIP()};
        printf("\x1b[0;0Hdlrun: duality receiver (R2)\n\n");
        printf("Owner     %-22s\n", state.ownerName);
        printf("Wi-Fi     %-22s\n", ASSOCSTATUS_STRINGS[status]);
        printf("Address   %-22s\n", status == ASSOCSTATUS_ASSOCIATED ? inet_ntoa(ip) : "-");
        printf("\nPairing code   %04lu\n", static_cast<unsigned long>(state.pairingCode));
        printf("\nBuilds received  %lu\n", static_cast<unsigned long>(state.buildsReceived));
        printf("Last: %-26s\n", state.lastResult);
        // At most 32 characters and no newline: on the last rows either one scrolls the screen.
        printf("\x1b[22;0HSTART quit, SELECT run.nds");

        // Wait for the next frame while letting the Wi-Fi thread run. Not swiWaitForVBlank: it
        // halts the CPU without switching threads, so the IP stack would never run.
        cothread_yield_irq(IRQ_VBLANK);
    }

    if (state.startRunNds)
    {
        // Half a second for the Wi-Fi thread to deliver the last "ok" to the PC.
        logLine("Starting run.nds...");
        for (int frame = 0; frame < 30; frame++)
            cothread_yield_irq(IRQ_VBLANK);
    }
    if (sockets.tcpListen >= 0)
        closesocket(sockets.tcpListen);
    if (sockets.udp >= 0)
        closesocket(sockets.udp);
    Wifi_DisconnectAP();
    Wifi_Deinit();
    if (state.startRunNds)
    {
        remote::LoaderDamageReport damage = remote::compareWithKeptLoader();
        if (damage.changedWords != 0)
        {
            // Shown for three seconds: which part of the loader's RAM was overwritten meanwhile.
            // The launch writes the kept copy back, so this is for finding the cause.
            logLine("Loader RAM overwritten: %lu words", static_cast<unsigned long>(damage.changedWords));
            logLine(" at +%lX .. +%lX", static_cast<unsigned long>(damage.firstChanged),
                    static_cast<unsigned long>(damage.lastChanged));
            for (int frame = 0; frame < 180; frame++)
                swiWaitForVBlank(); // Wi-Fi is off now: nothing needs to run meanwhile
        }
        stopWith(remote::startThroughResidentLoader(remote::ROM_PATH)); // returns only on failure
    }
    return 0;
}
