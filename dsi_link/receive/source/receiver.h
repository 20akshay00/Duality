// dlreceive's screens (scenes/receiver.scene.json; docs/learning/remote-run.html, R3b). The link itself is the
// engine's, in every dlreceive build ("link": "receiver" in project.json): it joins the access point
// saved in the DSi's Wi-Fi settings, answers the PC, saves a build the PC sends as
// sd:/duality/run.nds and starts it, so that quitting it comes back here. This script only shows
// what the link reports (platform/dsi_link.h) and passes on the buttons. dlreceive writes only to
// sd:/duality/ on the SD card, never to NAND.
//
// On the PC host (`run pc`) the values are made up, and "Run last build" pretends a build arrives.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/gui/texture_progress_bar.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/platform/dsi_link.h"

#include <cstdint>
#include <cstring>

/// dlreceive: shows the Wi-Fi link's state and starts or quits on request.
class Receiver : public Node2D
{
    DL_NODE(Receiver, Node2D)

public:
    /// The console's owner (top right).
    NodeRef<Label> owner;
    /// The pairing code, in large digits.
    NodeRef<Label> code;
    /// The DSi's address on the network.
    NodeRef<Label> address;
    /// The radio's state.
    NodeRef<Label> wifi;
    /// "PC watching" while a PC watches.
    NodeRef<Label> watching;
    /// What the build card says: arriving, being checked, or the last one.
    NodeRef<Label> buildTitle;
    /// The build card's second line: kilobytes, or the builds received.
    NodeRef<Label> buildDetail;
    /// The progress bar's first third.
    NodeRef<TextureProgressBar> barLeft;
    /// The progress bar's second third.
    NodeRef<TextureProgressBar> barMiddle;
    /// The progress bar's last third.
    NodeRef<TextureProgressBar> barRight;
    /// The oldest of the four event lines shown.
    NodeRef<Label> line0;
    /// The second event line.
    NodeRef<Label> line1;
    /// The third event line.
    NodeRef<Label> line2;
    /// The newest event line.
    NodeRef<Label> line3;
    /// "Run last build": disabled until run.nds exists.
    NodeRef<Button> run;
    /// Its text, faded while it's disabled.
    NodeRef<Label> runText;

    void process() override
    {
        if (input::pressed("run"))
            onRun();
        if (input::pressed("quit"))
            onQuit();

        const dsi_link::Status &link = dsi_link::status();
        if (!link.present)
        {
            wifi->setText("no link in this build");
            return;
        }
        owner->setText(link.ownerName);
        code->setText(link.pairingCodeText);
        address->setText(link.addressText);
        wifi->setText(link.wifiText);
        watching->setText(link.watched ? "PC watching" : "");
        showBuild(link);
        showEvents(link);
        run->disabled = !link.lastBuildSaved;
        runText->setColor(link.lastBuildSaved ? Color::rgb(31, 31, 31) : Color::rgb(23, 27, 31));
    }

    /// "Run last build" (or SELECT): starts sd:/duality/run.nds.
    void onRun() { dsi_link::request(dsi_link::Request::RunLastBuild); }

    /// "Quit to menu" (or START): back to TWiLight Menu++.
    void onQuit() { dsi_link::request(dsi_link::Request::QuitToMenu); }

private:
    static unsigned long kilobytes(uint32_t bytes) { return static_cast<unsigned long>(bytes / 1024); }

    void showBuild(const dsi_link::Status &link)
    {
        uint32_t done = 0;
        if (link.receiving)
        {
            buildTitle->setText("Receiving a build...");
            buildDetail->format("%lu of %lu KB", kilobytes(link.receivedBytes), kilobytes(link.totalBytes));
            done = link.receivedBytes;
        }
        else if (link.checking)
        {
            buildTitle->setText("Checking it on the SD card...");
            buildDetail->format("%lu of %lu KB read back", kilobytes(link.checkedBytes), kilobytes(link.totalBytes));
            done = link.checkedBytes;
        }
        else
        {
            buildTitle->setText(link.lastBuildSaved ? "run.nds is ready" : "No build yet");
            if (link.buildsReceived == 0)
                buildDetail->setText(link.lastBuildSaved ? "From an earlier session" : "Press Play in the editor");
            else
                buildDetail->format("%lu received; last: %s", static_cast<unsigned long>(link.buildsReceived),
                                    link.lastResult);
        }
        // The bar in thirds: each piece shows its share, 0..100.
        const bool busy = link.receiving || link.checking;
        const uint32_t ofThree = busy && link.totalBytes ? uint32_t(uint64_t(done) * 300 / link.totalBytes) : 0;
        TextureProgressBar *thirds[] = {barLeft.get(), barMiddle.get(), barRight.get()};
        for (uint32_t i = 0; i < 3; i++)
        {
            const uint32_t share = ofThree > 100 * i ? ofThree - 100 * i : 0;
            thirds[i]->setValue(fx12(int(share > 100 ? 100 : share)));
        }
    }

    void showEvents(const dsi_link::Status &link)
    {
        if (link.eventSerial == shownSerial_)
            return;
        shownSerial_ = link.eventSerial;
        Label *lines[] = {line0.get(), line1.get(), line2.get(), line3.get()};
        constexpr int SHOWN = 4;
        const int first = link.eventCount > SHOWN ? link.eventCount - SHOWN : 0;
        for (int i = 0; i < SHOWN; i++)
        {
            const int event = first + i;
            lines[i]->setText(event < link.eventCount ? link.events[event] : "");
        }
        // The newest line darker (the last one filled).
        const int newest = link.eventCount - first - 1;
        for (int i = 0; i < SHOWN; i++)
            lines[i]->setColor(i == newest ? Color::rgb(6, 6, 8) : Color::rgb(15, 16, 18));
    }

    uint32_t shownSerial_ = ~0u;
};
