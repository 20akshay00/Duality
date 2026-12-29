// The PC host's stand-in for the DSi's Wi-Fi link (platform/dsi_link.h): made-up values, so a
// screen that shows the link (dlreceive's) can be laid out with `run pc`. "Run last build" plays a
// pretend build arriving (three seconds of progress, then the check); "Quit" logs.

#pragma once

namespace pc_host {

void startDsiLinkStandIn(); // once, at init
void stepDsiLinkStandIn();  // once a frame

} // namespace pc_host
