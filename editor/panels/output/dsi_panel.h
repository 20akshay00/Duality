// DsiPanel: what a watched DSi says about its frames (docs/learning/remote-run.html, step R5). One bar
// per second for the last minute: its height the CPU time per frame on average, a tick at the
// slowest frame, a line at one frame's time (16.7 ms) and at two. A second that dropped frames
// is red. Hovering a bar shows all of that second's figures. Where a scene spends its frame on
// the hardware is what melonDS can't tell (it doesn't count cycles exactly).

#pragma once

#include "dsi_link/send/frames_history.h"

class DsiPanel
{
public:
    static constexpr const char *WINDOW_ID = "DSi###DsiPanel";

    // `receiver`: dlreceive is running, no game.
    void draw(const dsi_link::FramesHistory &frames, bool watching, bool receiver);
};
