// HostOptions: how the PC host starts, from its command line (main.cpp), read when the
// platform starts (platform.cpp). The editor's Play passes them (its debug options);
// by hand: `build/pc/NAME.exe --shapes --paused --monitor --scale 2 --mute`. PC only.

#pragma once

struct HostOptions
{
    bool showShapes = false;  // --shapes: collision shapes on from the start (F2 toggles)
    bool startPaused = false; // --paused: stop after the first frame (F6 resumes, F7 steps)
    bool openMonitor = false; // --monitor: the resource monitor open from the start (F4 toggles)
    int scale = 0;            // --scale N: the window's size, 1 to 4 (0: the default, 3)
};

HostOptions &hostOptions();
