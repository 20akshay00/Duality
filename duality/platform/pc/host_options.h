// HostOptions: how the PC host starts, from its command line (main.cpp), read when the
// platform starts (platform.cpp). The editor's Play passes them (its debug options);
// by hand: `build/pc/NAME.exe --shapes --paused --monitor --scale 2 --mute`. PC only.
//
// Replays (--input, --frames, --capture) let a session run a scene, act in it and look at it
// without a window in focus: the window stays hidden (unless --show), frames run as fast as the
// PC can go, there is no sound, and a panic exits with code 2 instead of opening a message box.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

struct HostOptions
{
    bool showShapes = false;  // --shapes: collision shapes on from the start (F2 toggles)
    bool startPaused = false; // --paused: stop after the first frame (F6 resumes, F7 steps)
    bool openMonitor = false; // --monitor: the resource monitor open from the start (F4 toggles)
    int scale = 0;            // --scale N: the window's size, 1 to 4 (0: the default, 3)
    // --window X Y W H: the window where an earlier run's was, opened without taking the keyboard (the
    // editor restarting the game after a script was saved, while its user types elsewhere). With --player
    // only the size counts: the windows stay side by side.
    std::optional<std::array<int, 4>> window;

    std::string inputPath;  // --input FILE: an input script (input_script.h) replaces the keyboard and mouse
    std::string recordPath; // --record FILE: the play written as an input script when the host quits
    int frames = 0;         // --frames N: quit after N frames (0: after the script's last frame and capture)
    std::vector<int> captureFrames; // --capture F1,F2 PATH: both screens saved as PATH-F1.png, ...
    std::string capturePath;
    bool showReplay = false; // --show: a replay's window shows (never taking focus) at the DS's speed
    std::vector<std::string> prints; // --print NODE:PROPERTY (repeatable): printed when the host quits
    std::string cameraPath; // --camera FILE: what the DSi cameras see (a PNG); without, a test card
    int player = 0; // --player N: one of several games side by side on this PC, each a console of its own:
                    // its owner is "Player N", 1 is on the left and 2 on the right, and from 2 on its
                    // saves are its own
    bool step = false;   // --step: a program plays, a few frames at a time, over stdin and stdout (pc_tools/step_session.h)
    bool remote = false; // --remote: the editor asks about the running tree on stdin (pc_tools/remote_messages.h)

    // A replay: the host runs on its own, with nobody at the window.
    bool replaying() const { return scripted() || frames > 0 || !captureFrames.empty(); }
    // Its input comes from an input script, not the keyboard and mouse: --input's, or the one each step brings.
    bool scripted() const { return !inputPath.empty() || step; }
    bool headless() const { return replaying() && !showReplay; }
};

HostOptions &hostOptions();
