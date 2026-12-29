// See debug_link.h.

#if defined(DL_LINK)

#include "duality/platform/nds/dsi_link/debug_link.h"

#include "duality/core/debug.h"
#include "duality/platform/dsi_link.h"
#include "duality/platform/nds/dsi_link/link_server.h"
#include "duality/platform/nds/dsi_link/resident_loader.h"
#include "duality/platform/platform.h"

#include <nds.h>
#include <sys/stat.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace debug_link {

namespace {

constexpr int GOODBYE_FRAMES = 30; // half a second for the Wi-Fi thread to deliver the last words
// dlreceive's share of a frame for an arriving build: most of it (60 fps is 16.7 ms), the rest for
// drawing the progress. Debug games take a build in one go (0).
constexpr uint32_t RECEIVER_BUDGET_MICROS = 12000;

dsi_link::LinkServer server;
bool started = false;
bool inLink = false;        // inside the server: a panic there must not re-enter it
uint32_t triedBuild = 0;    // buildsReceived when a received build was last started (or tried)
char returnPath[160] = {};  // dlreceive's path, from "--return-to=" (dlreceive itself: its own), else ""
uint32_t shownBuilds = ~0u; // buildsReceived when lastBuildSaved was last looked up
uint32_t linkTicks = 0;     // in poll() since the last report
uint32_t polledFrames = 0;

// The late-wake check (docs/learning/remote-run.html, "Costs"). The Wi-Fi thread runs while the main
// thread waits for VBlank; threads switch only when one yields, so a busy Wi-Fi thread can hold
// the game past the start of VBlank (line 192), eating the time its copies to the hardware need.
// Neither linkMicros nor the frame's CPU time sees that. So: the line the main thread wakes on,
// counted over 10 s and logged, with the raw values, when a frame woke late. Measured on the
// owner's DSi 2026-12-05 (cube, watched and not): never more than 3 lines (190 us) late.
constexpr int VBLANK_LINE = 192;
constexpr int LINES = 263;      // per frame, visible and VBlank
constexpr int LINE_NANOS = 63556; // one line: 355 dots at 5.59 MHz
constexpr int LATE_LINES = 3;   // more than the VBlank interrupt's own work should take
constexpr int WAKE_SECONDS = 10;
uint32_t wakeFrames = 0, wakeLinesSum = 0, wakeLinesMax = 0, wakesLate = 0, wakeSeconds = 0;
uint32_t wakeLatestLine = VBLANK_LINE; // the raw VCOUNT of the latest wake

void queueLogLine(const char *line, int length)
{
    server.queue(dsi_link::WatchKind::Log, line, uint32_t(length));
}

// A line for the log (and a watching PC) and for a status screen's events (dsi_link.h).
void say(const char *format, ...) __attribute__((format(printf, 1, 2)));
void say(const char *format, ...)
{
    char line[96];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    debug::log("%s", line);
    dsi_link::addEvent(line);
}

bool fileExists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}

#if defined(DL_RECEIVER)
// dlreceive's own path, from argv[0] as TWiLight gave it, for the builds it starts to come back to.
// TWiLight may write it as "fat:/...", which on a DSi BlocksDS reads as the slot-1 card, not the
// SD card: then "sd:/..." is tried too.
void findOwnPath()
{
    const char *given = (__system_argv->argvMagic == ARGV_MAGIC && __system_argv->argc > 0 && __system_argv->argv)
                            ? __system_argv->argv[0]
                            : nullptr;
    if (!given || !given[0])
    {
        debug::log("dlreceive: no argv[0]");
        return;
    }
    if (fileExists(given))
    {
        snprintf(returnPath, sizeof returnPath, "%s", given);
        return;
    }
    if (strncmp(given, "fat:", 4) == 0)
    {
        char onSd[sizeof returnPath];
        snprintf(onSd, sizeof onSd, "sd:%s", given + 4);
        if (fileExists(onSd))
        {
            snprintf(returnPath, sizeof returnPath, "%s", onSd);
            return;
        }
    }
    debug::log("dlreceive: argv[0] '%s' not found on the SD card", given);
}

// What TWiLight left in RAM, for a watching PC (reads only; R2's diagnosis, kept for the next one).
void logResidentLoader()
{
    const dsi_link::ResidentLoaderReport r = dsi_link::inspectResidentLoader();
    debug::log("loader: %s; stub %s, words %08lX %08lX %08lX %08lX", r.problem ? r.problem : "ready",
               r.stubFound ? r.stubLayout : "none", static_cast<unsigned long>(r.stubWords[0]),
               static_cast<unsigned long>(r.stubWords[1]), static_cast<unsigned long>(r.stubWords[2]),
               static_cast<unsigned long>(r.stubWords[3]));
    if (r.loaderOffset == 0)
        return;
    debug::log("loader: +%lu, %lu bytes, %s layout, header %08lX %08lX %08lX %08lX %08lX %08lX %08lX %08lX %08lX",
               static_cast<unsigned long>(r.loaderOffset), static_cast<unsigned long>(r.loaderSize),
               r.loaderLayout[0] ? r.loaderLayout : "unrecognised", static_cast<unsigned long>(r.header[0]),
               static_cast<unsigned long>(r.header[1]), static_cast<unsigned long>(r.header[2]),
               static_cast<unsigned long>(r.header[3]), static_cast<unsigned long>(r.header[4]),
               static_cast<unsigned long>(r.header[5]), static_cast<unsigned long>(r.header[6]),
               static_cast<unsigned long>(r.header[7]), static_cast<unsigned long>(r.header[8]));
    if (r.twilightMismatch)
        debug::log("loader: fails: %s; at dldiOffset %08lX %08lX", r.twilightMismatch,
                   static_cast<unsigned long>(r.atDldiOffset[0]), static_cast<unsigned long>(r.atDldiOffset[1]));
}
#endif

#if !defined(DL_RECEIVER)
// The argument dlreceive gave, if any. The engine's main() takes no arguments, so they are read
// where libnds keeps them for main: __system_argv's argc and argv (what main(argc, argv) gets).
void readReturnPath()
{
    if (__system_argv->argvMagic != ARGV_MAGIC || !__system_argv->argv)
        return;
    const size_t prefix = sizeof dsi_link::RETURN_TO_ARGUMENT - 1;
    for (int i = 1; i < __system_argv->argc; i++)
    {
        const char *argument = __system_argv->argv[i];
        if (argument && strncmp(argument, dsi_link::RETURN_TO_ARGUMENT, prefix) == 0)
            snprintf(returnPath, sizeof returnPath, "%s", argument + prefix);
    }
}
#endif

void stopSound()
{
    platform::stopMusic();
    platform::stopJingle();
    platform::stopPcmStream();
}

// A few frames of the link only, so the PC gets what was queued last.
void sayGoodbye()
{
    if (!started)
        return;
    for (int frame = 0; frame < GOODBYE_FRAMES; frame++)
    {
        server.poll();
        cothread_yield_irq(IRQ_VBLANK);
    }
    server.stop();
}

// Start run.nds (just received, or asked for), keeping the way back to dlreceive. Returns only when it
// can't, having said why.
void startSavedBuild()
{
    const char *returnTo = returnPath[0] ? returnPath : nullptr;
    // Point the loader first (it can refuse), so a refusal leaves the game and the link running.
    if (const char *problem = dsi_link::pointResidentLoaderAt(dsi_link::ROM_PATH, returnTo))
    {
        say("Can't start run.nds: %s", problem);
        return;
    }
    say("Starting run.nds...");
    sayGoodbye();
    dsi_link::startThroughResidentLoader(dsi_link::ROM_PATH, returnTo); // doesn't return
}

// Quit to the menu (the loader's "no file": TWiLight Menu++). Returns only when it can't.
void quitToMenu()
{
    if (const char *problem = dsi_link::pointResidentLoaderAt(nullptr, nullptr))
    {
        say("Can't quit to the menu: %s", problem);
        return;
    }
    say("Quitting to the menu...");
    sayGoodbye();
    dsi_link::startThroughResidentLoader(nullptr, nullptr); // doesn't return
}

#if !defined(DL_RECEIVER)
// The PC's Quit (the editor's Stop): back to dlreceive, as L+R+START+SELECT does; with no dlreceive to
// return to, where the loader points (the menu). Returns only when it can't.
void quitToReturnPath()
{
    const char *to = returnPath[0] ? returnPath : nullptr;
    // Point the loader first (it can refuse), so a refusal leaves the game and the link running.
    if (const char *problem = dsi_link::pointResidentLoaderAt(to, nullptr))
    {
        say("Can't quit: %s", problem);
        return;
    }
    say("Quitting (asked by the PC)...");
    sayGoodbye();
    dsi_link::startThroughResidentLoader(to, nullptr); // doesn't return
}
#endif

// The DSi's IPv4 address (network order: the first number in the lowest byte) as text.
void formatAddress(uint32_t address, char *out, size_t size)
{
    if (address == 0)
        snprintf(out, size, "-");
    else
        snprintf(out, size, "%lu.%lu.%lu.%lu", static_cast<unsigned long>(address & 0xFF),
                 static_cast<unsigned long>((address >> 8) & 0xFF),
                 static_cast<unsigned long>((address >> 16) & 0xFF), static_cast<unsigned long>(address >> 24));
}

// What a status screen shows (dsi_link.h), once a frame.
void updateStatus()
{
    dsi_link::Status &s = dsi_link::writableStatus();
    s.present = true;
    const uint32_t address = server.address();
    s.connected = address != 0;
    snprintf(s.wifiText, sizeof s.wifiText, "%s", started ? server.wifiStatusText() : "no link");
    formatAddress(address, s.addressText, sizeof s.addressText);
    snprintf(s.ownerName, sizeof s.ownerName, "%s", server.ownerName());
    snprintf(s.pairingCodeText, sizeof s.pairingCodeText, "%04lu",
             static_cast<unsigned long>(server.pairingCode() % 10000));
    s.watched = server.watched();
    s.buildsReceived = server.buildsReceived();
    snprintf(s.lastResult, sizeof s.lastResult, "%s", server.lastResult());
    const dsi_link::RomReceiver &rom = server.rom();
    s.receiving = rom.stage() == dsi_link::RomReceiver::Stage::Receiving;
    s.checking = rom.stage() == dsi_link::RomReceiver::Stage::Checking;
    s.receivedBytes = rom.have();
    s.checkedBytes = rom.checked();
    s.totalBytes = rom.total();
    // The SD card only when a build may have changed it, not every frame.
    if (shownBuilds != s.buildsReceived && platform::storageAvailable())
    {
        shownBuilds = s.buildsReceived;
        s.lastBuildSaved = fileExists(dsi_link::ROM_PATH);
    }
}

void actOnRequest()
{
    switch (dsi_link::takeRequest())
    {
    case dsi_link::Request::None:
        break;
    case dsi_link::Request::RunLastBuild:
        if (!dsi_link::status().lastBuildSaved)
            say("No build on the SD card yet.");
        else
            startSavedBuild();
        break;
    case dsi_link::Request::QuitToMenu:
        quitToMenu();
        break;
    }
}

// The link's share of a frame: the network, then what it asks for.
void pollLink()
{
    inLink = true;
    const uint32_t before = platform::ticks();
    server.poll();
    linkTicks += platform::ticks() - before;
    polledFrames++;
    inLink = false;
#if !defined(DL_RECEIVER)
    if (server.takeQuitAsked())
        quitToReturnPath();
#endif
    // Each build received is started once (a refusal isn't retried every frame).
    if (server.buildSaved() && server.buildsReceived() != triedBuild)
    {
        triedBuild = server.buildsReceived();
        startSavedBuild();
    }
}

} // namespace

void start()
{
    // A crash (data abort, undefined instruction) shows the registers, not only its name.
    defaultExceptionHandler();
    // First, before anything can touch the loader's RAM (resident_loader.h).
    const bool loaderKept = dsi_link::keepResidentLoader();
    debug::setLineSink(queueLogLine);
    dsi_link::writableStatus().present = true;
    snprintf(dsi_link::writableStatus().wifiText, sizeof dsi_link::Status::wifiText, "starting");

#if defined(DL_RECEIVER)
    // dlreceive: the builds it starts come back to it, and quitting dlreceive itself (the power button,
    // L+R+START+SELECT) goes to the menu, even when a debug build had pointed the loader here.
    if (platform::storageAvailable())
    {
        findOwnPath();
        logResidentLoader();
    }
    if (!loaderKept)
        say("No loader in RAM: start dlreceive from TWiLight Menu++.");
    else if (const char *problem = dsi_link::pointResidentLoaderAt(nullptr, nullptr))
        say("Can't point the loader at the menu: %s", problem);
    if (loaderKept && !returnPath[0])
        say("Own path unknown: a build won't return here.");
#else
    readReturnPath();
    if (!loaderKept)
        debug::log("link: no loader in RAM (not started from TWiLight or dlreceive): a sent build is saved but won't start");
    else if (returnPath[0])
    {
        const char *problem = nullptr;
        if (platform::storageAvailable())
            problem = dsi_link::pointResidentLoaderAt(returnPath, nullptr);
        if (problem)
            debug::log("link: quit can't return to dlreceive (%s): %s", returnPath, problem);
        else
            debug::log("link: quit returns to %s", returnPath);
    }
    else
        debug::log("link: started without --return-to (argc %d): quit goes where it did before",
                   __system_argv->argvMagic == ARGV_MAGIC ? __system_argv->argc : -1);
#endif

    if (!platform::storageAvailable())
    {
        say("No SD card: no Wi-Fi link.");
        snprintf(dsi_link::writableStatus().wifiText, sizeof dsi_link::Status::wifiText, "no SD card");
        return;
    }
    dsi_link::LinkServerHooks hooks;
    hooks.note = dsi_link::addEvent; // the server's events, for a status screen
    hooks.beforeReceiving = stopSound;
#if !defined(DL_RECEIVER)
    hooks.quittable = true;
#endif
    if (!server.start(platform::gameName, hooks))
    {
        say("Wi-Fi: %s", server.problem());
        snprintf(dsi_link::writableStatus().wifiText, sizeof dsi_link::Status::wifiText, "failed");
        return;
    }
#if defined(DL_RECEIVER)
    server.setReceiveBudget(RECEIVER_BUDGET_MICROS);
#endif
    started = true;
}

bool wifiJoined() { return started && server.address() != 0; }

void beforeVBlank()
{
    if (started)
    {
        pollLink();
        updateStatus();
    }
    actOnRequest();
}

void waitForVBlank()
{
    cothread_yield_irq(IRQ_VBLANK);
    // Lines since VBlank began; a wake past the end of VBlank wraps into the next frame's lines.
    const uint32_t line = REG_VCOUNT;
    const uint32_t late = (line + LINES - VBLANK_LINE) % LINES;
    wakeFrames++;
    wakeLinesSum += late;
    if (late > wakeLinesMax)
    {
        wakeLinesMax = late;
        wakeLatestLine = line;
    }
    if (late > LATE_LINES)
        wakesLate++;
}

void reportSecond(int frames, int dropped, uint32_t meanMicros, uint32_t slowestMicros, int polygons,
                  int vertices)
{
    dsi_link::FramesReport report = {};
    report.frames = uint16_t(frames);
    report.dropped = uint16_t(dropped);
    report.meanMicros = meanMicros;
    report.slowestMicros = slowestMicros;
    report.linkMicros = polledFrames ? platform::ticksToMicros(linkTicks / polledFrames) : 0;
    report.polygons = uint16_t(polygons);
    report.vertices = uint16_t(vertices);
    linkTicks = polledFrames = 0;
    server.queue(dsi_link::WatchKind::Frames, &report, sizeof report);

    if (++wakeSeconds >= WAKE_SECONDS && wakeFrames > 0)
    {
        if (wakesLate > 0)
        {
            const uint32_t meanTenths = wakeLinesSum * 10 / wakeFrames;
            debug::log("link: VBlank wake, last %d s: %lu frames, mean %lu.%lu lines after line %d, "
                       "latest %lu lines (VCOUNT %lu, %lu us); %lu frames over %d lines late",
                       WAKE_SECONDS, (unsigned long)wakeFrames, (unsigned long)(meanTenths / 10),
                       (unsigned long)(meanTenths % 10), VBLANK_LINE, (unsigned long)wakeLinesMax,
                       (unsigned long)wakeLatestLine, (unsigned long)(wakeLinesMax * LINE_NANOS / 1000),
                       (unsigned long)wakesLate, LATE_LINES);
        }
        wakeFrames = wakeLinesSum = wakeLinesMax = wakesLate = wakeSeconds = 0;
        wakeLatestLine = VBLANK_LINE;
    }
}

void afterPanic(const char *message, const char *file, int line)
{
    // A panic inside the link itself, or with no link: halt as release builds do.
    if (inLink || !started)
        for (;;)
            cothread_yield_irq(IRQ_VBLANK);

    char payload[dsi_link::MAX_MESSAGE_BYTES];
    int length = snprintf(payload, sizeof payload, "%s\n%d\n%s", file, line, message);
    if (length >= int(sizeof payload))
        length = sizeof payload - 1;
    server.queue(dsi_link::WatchKind::Panic, payload, uint32_t(length));
    for (;;)
    {
        pollLink(); // the next build still arrives (quitting is the ARM7's, through libnds's FIFO thread)
        cothread_yield_irq(IRQ_VBLANK);
    }
}

} // namespace debug_link

#endif // DL_LINK
