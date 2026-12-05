// See debug_link.h.

#if defined(DL_LINK)

#include "duality/platform/nds/remote/debug_link.h"

#include "duality/core/debug.h"
#include "duality/platform/nds/remote/link_server.h"
#include "duality/platform/nds/remote/resident_loader.h"
#include "duality/platform/platform.h"

#include <nds.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace debug_link {

namespace {

constexpr int GOODBYE_FRAMES = 30; // half a second for the Wi-Fi thread to deliver the last words

remote::LinkServer server;
bool started = false;
bool inLink = false;        // inside the server: a panic there must not re-enter it
bool launchFailed = false;  // a received build couldn't be started: don't retry every frame
char returnPath[160] = {};  // dlrun's path, from "--return-to=", else ""
uint32_t linkTicks = 0;     // in poll() since the last report
uint32_t polledFrames = 0;

void queueLogLine(const char *line, int length)
{
    server.queue(remote::WatchKind::Log, line, uint32_t(length));
}

// The argument dlrun gave, if any. The engine's main() takes no arguments, so they are read
// where libnds keeps them for main: __system_argv's argc and argv (what main(argc, argv) gets).
void readReturnPath()
{
    if (__system_argv->argvMagic != ARGV_MAGIC || !__system_argv->argv)
        return;
    const size_t prefix = sizeof remote::RETURN_TO_ARGUMENT - 1;
    for (int i = 1; i < __system_argv->argc; i++)
    {
        const char *argument = __system_argv->argv[i];
        if (argument && strncmp(argument, remote::RETURN_TO_ARGUMENT, prefix) == 0)
            snprintf(returnPath, sizeof returnPath, "%s", argument + prefix);
    }
}

void stopSound()
{
    platform::stopMusic();
    platform::stopJingle();
    platform::stopPcmStream();
}

// A few frames of the link only, so the PC gets what was queued last.
void sayGoodbye()
{
    for (int frame = 0; frame < GOODBYE_FRAMES; frame++)
    {
        server.poll();
        cothread_yield_irq(IRQ_VBLANK);
    }
    server.stop();
}

// A build arrived and is saved: start it, keeping the way back to dlrun.
void startReceivedBuild()
{
    const char *returnTo = returnPath[0] ? returnPath : nullptr;
    // Point the loader first (it can refuse), so a refusal leaves the game and the link running.
    if (const char *problem = remote::pointResidentLoaderAt(remote::ROM_PATH, returnTo))
    {
        debug::log("link: can't start the new build: %s", problem);
        launchFailed = true;
        return;
    }
    debug::log("link: starting the new build");
    sayGoodbye();
    remote::startThroughResidentLoader(remote::ROM_PATH, returnTo); // doesn't return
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
    if (server.buildSaved() && !launchFailed)
        startReceivedBuild();
}

} // namespace

void start()
{
    // A crash (data abort, undefined instruction) shows the registers, not only its name.
    defaultExceptionHandler();
    // First, before anything can touch the loader's RAM (resident_loader.h).
    const bool loaderKept = remote::keepResidentLoader();
    debug::setLineSink(queueLogLine);
    readReturnPath();

    if (!loaderKept)
        debug::log("link: no loader in RAM (not started from TWiLight or dlrun): a sent build is saved but won't start");
    else if (returnPath[0])
    {
        const char *problem = nullptr;
        if (platform::storageAvailable())
            problem = remote::pointResidentLoaderAt(returnPath, nullptr);
        if (problem)
            debug::log("link: quit can't return to dlrun (%s): %s", returnPath, problem);
        else
            debug::log("link: quit returns to %s", returnPath);
    }
    else
        debug::log("link: started without --return-to (argc %d): quit goes where it did before",
                   __system_argv->argvMagic == ARGV_MAGIC ? __system_argv->argc : -1);

    if (!platform::storageAvailable())
    {
        debug::log("link: no SD card: no Wi-Fi link");
        return;
    }
    remote::LinkServerHooks hooks;
    hooks.beforeReceiving = stopSound;
    if (!server.start(platform::gameName, hooks))
    {
        debug::log("link: %s", server.problem());
        return;
    }
    started = true;
}

void beforeVBlank()
{
    if (started)
        pollLink();
}

void waitForVBlank()
{
    cothread_yield_irq(IRQ_VBLANK);
}

void reportSecond(int frames, int dropped, uint32_t meanMicros, uint32_t slowestMicros, int polygons,
                  int vertices)
{
    remote::FramesReport report = {};
    report.frames = uint16_t(frames);
    report.dropped = uint16_t(dropped);
    report.meanMicros = meanMicros;
    report.slowestMicros = slowestMicros;
    report.linkMicros = polledFrames ? platform::ticksToMicros(linkTicks / polledFrames) : 0;
    report.polygons = uint16_t(polygons);
    report.vertices = uint16_t(vertices);
    linkTicks = polledFrames = 0;
    server.queue(remote::WatchKind::Frames, &report, sizeof report);
}

void afterPanic(const char *message, const char *file, int line)
{
    // A panic inside the link itself, or with no link: halt as release builds do.
    if (inLink || !started)
        for (;;)
            cothread_yield_irq(IRQ_VBLANK);

    char payload[remote::MAX_MESSAGE_BYTES];
    int length = snprintf(payload, sizeof payload, "%s\n%d\n%s", file, line, message);
    if (length >= int(sizeof payload))
        length = sizeof payload - 1;
    server.queue(remote::WatchKind::Panic, payload, uint32_t(length));
    for (;;)
    {
        pollLink(); // the next build still arrives (quitting is the ARM7's: exit_in_interrupt.cpp)
        cothread_yield_irq(IRQ_VBLANK);
    }
}

} // namespace debug_link

#endif // DL_LINK
