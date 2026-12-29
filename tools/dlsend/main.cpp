// dlsend: send a build to a DSi running dlreceive.nds or a debug build (docs/learning/remote-run.html).
//
//   dlsend GAME.nds                  find the DSi and send; asks for the pairing code once
//   dlsend GAME.nds --code 1234      the code the DSi shows (remembered per DSi afterwards)
//   dlsend GAME.nds --to 192.168.137.36   when several DSis answer, or Find gets no answer
//   dlsend GAME.nds --watch          send, then print what the DSi says (logs, panics) until
//                                    Ctrl+C; --frames adds a line of frame figures each second
//   dlsend --watch                   watch without sending
//   dlsend --find                    list the DSis that answer
//
// Exit code 0 when the DSi confirmed the build (checksum matched, saved as sd:/duality/run.nds).

#include "dsi_link/send/dsi_watcher.h"
#include "dsi_link/protocol.h"
#include "dsi_link/send/sender.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {

volatile std::sig_atomic_t interrupted = 0;

int usage()
{
    std::fprintf(stderr, "usage: dlsend GAME.nds [--code NNNN] [--to ADDRESS] [--watch [--frames]]\n"
                         "       dlsend --watch [--frames]\n"
                         "       dlsend --find\n");
    return 2;
}

// Prints what the DSi says until Ctrl+C (or another program takes the DSi over).
int watch(const std::string &mac, bool frames)
{
    std::signal(SIGINT, [](int) { interrupted = 1; });
    dsi_link::DsiWatcher watcher;
    watcher.start(mac, [frames](const dsi_link::WatchEvent &event) {
        if (!event.isMessage)
        {
            std::printf("[link] %s\n", event.status.c_str());
        }
        else if (event.message.kind != dsi_link::WatchKind::Frames || frames)
        {
            std::string line = dsi_link::describeWatchMessage(event.message);
            if (!line.empty())
                std::printf("%s%s\n", event.message.kind == dsi_link::WatchKind::Log ? "" : "[dsi] ", line.c_str());
        }
        std::fflush(stdout);
    });
    while (!interrupted && watcher.running())
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    watcher.stop();
    return 0;
}

std::vector<dsi_link::FoundDsi> findWithRetry()
{
    // Two tries: the DSi's radio may be dozing (round trips of 250 ms were measured).
    for (int attempt = 0; attempt < 2; attempt++)
    {
        std::string error;
        auto found = dsi_link::findDsis(1500, error);
        if (!error.empty())
        {
            std::fprintf(stderr, "Find: %s\n", error.c_str());
            return {};
        }
        if (!found.empty())
            return found;
    }
    return {};
}

void printDsi(const dsi_link::FoundDsi &dsi)
{
    std::printf("  %-15s  %s  %s%s\n", dsi.address.c_str(), dsi.mac.c_str(), dsi.ownerName.c_str(),
                dsi.linkVersion == dsi_link::LINK_VERSION ? "" : "  (other link version: update dlreceive.nds)");
}

} // namespace

int main(int argc, char **argv)
{
    std::string romPath, address;
    uint32_t code = 0;
    bool findOnly = false, watchAfter = false, frames = false;
    for (int i = 1; i < argc; i++)
    {
        std::string argument = argv[i];
        if (argument == "--find")
            findOnly = true;
        else if (argument == "--watch")
            watchAfter = true;
        else if (argument == "--frames")
            frames = true;
        else if (argument == "--code" && i + 1 < argc)
            code = uint32_t(std::strtoul(argv[++i], nullptr, 10));
        else if (argument == "--to" && i + 1 < argc)
            address = argv[++i];
        else if (!argument.empty() && argument[0] != '-' && romPath.empty())
            romPath = argument;
        else
            return usage();
    }
    if (!findOnly && romPath.empty() && !watchAfter)
        return usage();
    if (romPath.empty() && watchAfter)
        return watch("", frames);

    std::vector<dsi_link::FoundDsi> found = findWithRetry();
    if (findOnly)
    {
        if (found.empty())
        {
            std::printf("No DSi answered. Is dlreceive.nds running and on the same network as the PC?\n");
            return 1;
        }
        for (const auto &dsi : found)
            printDsi(dsi);
        return 0;
    }

    // Which DSi.
    const dsi_link::FoundDsi *target = nullptr;
    int matches = 0;
    for (const auto &dsi : found)
        if (address.empty() || dsi.address == address)
        {
            target = &dsi;
            matches++;
        }
    if (matches > 1)
        target = nullptr; // ambiguous
    if (!target && address.empty())
    {
        if (found.empty())
            std::fprintf(stderr, "No DSi answered. Is dlreceive.nds running and on the same network as the PC?\n");
        else
        {
            std::fprintf(stderr, "Several DSis answered; pick one with --to:\n");
            for (const auto &dsi : found)
                printDsi(dsi);
        }
        return 1;
    }
    if (target)
    {
        address = target->address;
        std::printf("DSi %s (%s) at %s\n", target->ownerName.c_str(), target->mac.c_str(), address.c_str());
        if (target->linkVersion != dsi_link::LINK_VERSION)
        {
            std::fprintf(stderr, "Its dlreceive.nds speaks link version %u, this dlsend %u: copy the new dlreceive.nds.\n",
                         unsigned(target->linkVersion), unsigned(dsi_link::LINK_VERSION));
            return 1;
        }
    }

    // The pairing code: typed, or remembered for this DSi.
    bool typedCode = code != 0;
    if (!typedCode && target)
        code = dsi_link::loadPairingCode(target->mac);
    if (code == 0)
    {
        std::fprintf(stderr, "Not paired yet: add --code with the 4-digit code dlreceive shows on the DSi.\n");
        return 1;
    }

    std::ifstream file(romPath, std::ios::binary);
    if (!file)
    {
        std::fprintf(stderr, "Can't open %s\n", romPath.c_str());
        return 1;
    }
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    auto start = std::chrono::steady_clock::now();
    int lastPercent = -1;
    std::string failure = dsi_link::sendRom(address, code, rom, [&](uint32_t sent, uint32_t total) {
        int percent = int(uint64_t(sent) * 100 / total);
        if (percent != lastPercent)
        {
            std::printf("\r  sending %3d %%  (%u / %u KB)", percent, unsigned(sent / 1024), unsigned(total / 1024));
            std::fflush(stdout);
            lastPercent = percent;
        }
    });
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (lastPercent >= 0)
        std::printf("\n");

    if (!failure.empty())
    {
        std::fprintf(stderr, "Failed: %s\n", failure.c_str());
        if (failure == "wrong pairing code")
            std::fprintf(stderr, "Give the code the DSi shows with --code.\n");
        return 1;
    }
    if (typedCode && target)
        dsi_link::savePairingCode(target->mac, code);
    std::printf("Saved on the DSi as sd:/duality/run.nds (%u KB in %.1f s, %.0f KB/s, checksum matched).\n",
                unsigned(rom.size() / 1024), seconds, rom.size() / 1024.0 / seconds);
    if (watchAfter)
        return watch(target ? target->mac : "", frames);
    return 0;
}
