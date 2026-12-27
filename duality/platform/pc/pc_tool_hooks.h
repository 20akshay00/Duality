// PcToolHooks: what the PC platform (platform.cpp, audio.cpp) asks of the PC host's tooling in
// duality/pc_tools: the resource monitor (F4), scene-file reloading (F5), the collision-shape
// overlay (F2). The tooling reads the node tree, layers above the platform, so the platform can't
// include it: the PC host's main.cpp fills these in (pc_tools::install) before the app starts.
// A hook left null does nothing. PC only.

#pragma once

#include "duality/platform/display_state.h"

#include <SDL3/SDL.h>

#include <cstdint>

class DisplayEmulator;
class InputScript;

struct PcToolHooks
{
    // The game's window is open (platform::init).
    void (*started)(SDL_Window *window) = nullptr;
    // An event, before the game sees it; `paused`: while F6 holds the game. True: the tooling took
    // it (the monitor's window, F4), so the game doesn't see it.
    bool (*handleEvent)(const SDL_Event &event, bool paused) = nullptr;
    // Once a frame, after the input: scene files saved since are reloaded at the frame's end.
    void (*pollFiles)() = nullptr;
    // Between frames, and while F6 holds the game: the editor's requests since are answered, its live
    // edits applied (--remote, the editor's Remote tree).
    void (*answerEditor)() = nullptr;
    // --step: asked before `frame` when the last step's frames have run. True: `script` holds the input up to
    // `lastFrame`. False: the host quits.
    bool (*nextStep)(int frame, InputScript &script, int &lastFrame) = nullptr;
    // Drawing over the frame's two pictures (screens[0] the main engine's), before they are shown.
    void (*drawOver)(uint32_t *screens[2], const DisplayState &state) = nullptr;
    // The frame was shown; displayMicros: the display emulator's time for it.
    void (*frameShown)(const DisplayEmulator &engine, const DisplayState &state, uint32_t displayMicros) = nullptr;
    // A sound effect started (Maxmod's ID and rate; handle 0: it can't be stopped), or was stopped.
    void (*effectStarted)(int id, int rate, int handle) = nullptr;
    void (*effectStopped)(int handle) = nullptr;
    // The host is about to quit, with SDL and the platform still up.
    void (*quitting)() = nullptr;
};

PcToolHooks &pcToolHooks();
