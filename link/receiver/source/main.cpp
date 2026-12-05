// dlrun: the receiver (steps R1-R3 of docs/remote-run.html). Start it once from TWiLight Menu++.
//
// The link itself is the engine's (duality/platform/nds/remote/link_server.h), the same code every
// debug build carries: it joins the access point saved in the DSi's Wi-Fi settings, answers the
// PC's Find, saves a build the PC sends as sd:/duality/run.nds, and tells a watching PC what
// happens. dlrun adds the screens and starts the saved build through the loader TWiLight left in
// RAM (resident_loader.h), passing its own path so that quitting the build comes back here.
// It writes only to sd:/duality/ on the SD card, never to NAND.
//
// Top screen: status. Bottom screen: events, scrolling. START quits to TWiLight Menu++, SELECT
// starts run.nds.

#include <nds.h>
#include <dswifi9.h> // before arpa/inet.h, which declares inet_ntoa without C linkage on its own
#include <fat.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/stat.h>
#include <unistd.h> // _exit
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "duality/platform/nds/remote/link_server.h"
#include "duality/platform/nds/remote/resident_loader.h"
#include "link/protocol.h"

namespace {

PrintConsole topConsole;
PrintConsole bottomConsole;
remote::LinkServer server;
char ownPath[160] = {}; // where dlrun.nds is, for the builds it starts to come back to; "" unknown

constexpr int GOODBYE_FRAMES = 30; // half a second for the Wi-Fi thread to deliver the last answer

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

// The server's events: on the bottom screen (it also tells a watching PC itself).
void noteLine(const char *line)
{
    logLine("%s", line);
}

// Everything else dlrun says: on the bottom screen and to a watching PC.
void tell(const char *format, ...) __attribute__((format(printf, 1, 2)));
void tell(const char *format, ...)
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
    logLine("%s", line);
    server.queue(remote::WatchKind::Log, line, u32(length));
}

void showProgress(u32 have, u32 size)
{
    printf("\x1b[13;0HReceiving %6lu / %6lu KB  ", static_cast<unsigned long>(have / 1024),
           static_cast<unsigned long>(size / 1024));
}

[[noreturn]] void stopWith(const char *message)
{
    tell("%s", message);
    logLine("Power off, or START to quit.");
    for (;;)
    {
        server.poll();
        cothread_yield_irq(IRQ_VBLANK);
        scanKeys();
        if (keysDown() & KEY_START)
        {
            server.stop();
            remote::startThroughResidentLoader(nullptr, nullptr); // returns only on failure
            exit(0);
        }
    }
}

bool fileExists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}

// dlrun's own path, from argv[0] as TWiLight gave it. TWiLight may write it as "fat:/...", which
// on a DSi BlocksDS reads as the slot-1 card, not the SD card: then "sd:/..." is tried too.
void findOwnPath(int argc, char **argv)
{
    if (argc < 1 || !argv || !argv[0] || !argv[0][0])
    {
        logLine("argv[0]: none (argc %d)", argc);
        return;
    }
    logLine("argv[0]: %s", argv[0]);
    if (fileExists(argv[0]))
    {
        snprintf(ownPath, sizeof ownPath, "%s", argv[0]);
        return;
    }
    if (strncmp(argv[0], "fat:", 4) == 0)
    {
        char onSd[sizeof ownPath];
        snprintf(onSd, sizeof onSd, "sd:%s", argv[0] + 4);
        if (fileExists(onSd))
        {
            snprintf(ownPath, sizeof ownPath, "%s", onSd);
            return;
        }
    }
    logLine(" (not found on the SD card)");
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
        logLine(" quit went to: sd:/BOOT.NDS");
    else
        logLine(" quit went to: cluster %lu", static_cast<unsigned long>(report.fileCluster));
    u32 ownCluster = ownPath[0] ? remote::firstClusterOf(ownPath) : 0;
    logLine(" dlrun.nds: cluster %lu", static_cast<unsigned long>(ownCluster));
}

void drawStatus()
{
    in_addr ip = {server.address()};
    printf("\x1b[0;0Hdlrun: duality receiver (R3)\n\n");
    printf("Owner     %-22s\n", server.ownerName());
    printf("Wi-Fi     %-22s\n", server.wifiStatusText());
    printf("Address   %-22s\n", ip.s_addr ? inet_ntoa(ip) : "-");
    printf("\nPairing code   %04lu\n", static_cast<unsigned long>(server.pairingCode()));
    printf("\nBuilds received  %lu\n", static_cast<unsigned long>(server.buildsReceived()));
    printf("Last: %-26s\n", server.lastResult());
    printf("PC watching: %-19s\n", server.watched() ? "yes" : "no");
    // At most 32 characters and no newline: on the last rows either one scrolls the screen.
    printf("\x1b[22;0HSTART quit, SELECT run.nds");
}

} // namespace

int main(int argc, char **argv)
{
    // A crash shows the registers (pc = the crashing instruction), not only "data abort".
    defaultExceptionHandler();
    // First of all, before the SD card or Wi-Fi can touch it.
    bool loaderKept = remote::keepResidentLoader();

    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&topConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    consoleInit(&bottomConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);
    consoleSelect(&topConsole);
    logLine(loaderKept ? "Loader kept at start." : "No loader kept at start.");

    if (!fatInitDefault())
        stopWith("No SD card (fatInitDefault failed).");
    findOwnPath(argc, argv);
    logResidentLoader();
    // A debug build pointed the loader at dlrun (its way back here); quitting dlrun itself (power
    // button, L+R+START+SELECT) should go to the menu, so point it there again.
    if (loaderKept)
        if (const char *problem = remote::pointResidentLoaderAt(nullptr, nullptr))
            tell("Can't point the loader at the menu: %s", problem);

    remote::LinkServerHooks hooks;
    hooks.note = noteLine;
    hooks.progress = showProgress;
    logLine("Starting Wi-Fi...");
    if (!server.start("dlrun", hooks))
        stopWith(server.problem());
    if (!ownPath[0])
        tell("Own path unknown: quitting a build won't return here.");

    bool startRunNds = false;
    for (;;)
    {
        scanKeys();
        if (keysDown() & KEY_START)
            break;
        if ((keysDown() & KEY_SELECT) && fileExists(remote::ROM_PATH))
            startRunNds = true;
        server.poll();
        if (server.buildSaved())
        {
            printf("\x1b[13;0H%-32s", "");
            startRunNds = true;
        }
        if (startRunNds)
            break;
        drawStatus();
        // Wait for the next frame while letting the Wi-Fi thread run. Not swiWaitForVBlank: it
        // halts the CPU without switching threads, so the IP stack would never run.
        cothread_yield_irq(IRQ_VBLANK);
    }

    tell(startRunNds ? "Starting run.nds..." : "Quitting to TWiLight Menu++...");
    for (int frame = 0; frame < GOODBYE_FRAMES; frame++)
    {
        server.poll();
        cothread_yield_irq(IRQ_VBLANK);
    }
    server.stop();
    // run.nds gets "--return-to=<dlrun's path>"; the menu is the loader's "no file" (BOOT.NDS).
    const char *problem = startRunNds
                              ? remote::startThroughResidentLoader(remote::ROM_PATH, ownPath[0] ? ownPath : nullptr)
                              : remote::startThroughResidentLoader(nullptr, nullptr);
    stopWith(problem); // only reached on failure
}
