#include "duality/platform/pc/dsi_link_stand_in.h"

#include "duality/core/debug.h"
#include "duality/platform/dsi_link.h"

#include <cstdio>

namespace pc_host {

namespace {

constexpr uint32_t PRETEND_BYTES = 1360896; // the showcase's ROM
constexpr uint32_t RECEIVE_FRAMES = 180, CHECK_FRAMES = 30;
uint32_t pretendFrame = 0; // 0: no pretend build arriving

} // namespace

void startDsiLinkStandIn()
{
    dsi_link::Status &s = dsi_link::writableStatus();
    s.present = true;
    s.standIn = true;
    s.connected = true;
    std::snprintf(s.wifiText, sizeof s.wifiText, "connected");
    std::snprintf(s.addressText, sizeof s.addressText, "192.168.137.36");
    std::snprintf(s.ownerName, sizeof s.ownerName, "PC host");
    std::snprintf(s.pairingCodeText, sizeof s.pairingCodeText, "4817");
    s.watched = true;
    s.lastBuildSaved = true;
    s.buildsReceived = 2;
    std::snprintf(s.lastResult, sizeof s.lastResult, "saved run.nds");
    dsi_link::addEvent("Wi-Fi: connected");
    dsi_link::addEvent("Ready at 192.168.137.36.");
    dsi_link::addEvent("A PC is watching.");
}

void stepDsiLinkStandIn()
{
    dsi_link::Status &s = dsi_link::writableStatus();
    switch (dsi_link::takeRequest())
    {
    case dsi_link::Request::None:
        break;
    case dsi_link::Request::RunLastBuild:
        if (pretendFrame == 0)
        {
            debug::log("dsi_link (PC stand-in): pretending a build arrives");
            dsi_link::addEvent("Receiving 1329 KB...");
            pretendFrame = 1;
        }
        break;
    case dsi_link::Request::QuitToMenu:
        debug::log("dsi_link (PC stand-in): would quit to the menu");
        dsi_link::addEvent("Quitting to the menu... (not on the PC)");
        break;
    }
    if (pretendFrame == 0)
        return;
    s.totalBytes = PRETEND_BYTES;
    if (pretendFrame <= RECEIVE_FRAMES)
    {
        s.receiving = true;
        s.receivedBytes = uint32_t(uint64_t(PRETEND_BYTES) * pretendFrame / RECEIVE_FRAMES);
    }
    else if (pretendFrame <= RECEIVE_FRAMES + CHECK_FRAMES)
    {
        s.receiving = false;
        s.checking = true;
        s.checkedBytes = uint32_t(uint64_t(PRETEND_BYTES) * (pretendFrame - RECEIVE_FRAMES) / CHECK_FRAMES);
    }
    else
    {
        s.checking = false;
        s.buildsReceived++;
        dsi_link::addEvent("Saved run.nds (CRC 1A2B3C4D).");
        pretendFrame = 0;
        return;
    }
    pretendFrame++;
}

} // namespace pc_host
