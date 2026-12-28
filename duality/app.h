// The frame loop. The engine owns it; the game supplies a root node.
//
// Each frame:
//   input -> tree.process() -> tree.propagate() -> renderer -> present (wait for VBlank, copy)
//
// Timing model: one update per display frame, locked to VBlank (59.83 Hz).
// There is no dt: speeds are per frame. If a frame overruns, the game slows
// down for that frame rather than skipping ahead, which keeps it deterministic.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstdint>

class FrameWatch;

// The stages of a frame, in the order the loop runs them (app.cpp). Present is
// not one: on the DS it waits for VBlank, on the PC it also draws the window.
enum class FrameStage : uint8_t
{
    Input,      // pollInput, input::update, the lid
    Gui,        // focus, taps, Button::pressed
    Process,    // every node's process(), and a transition's next frame
    Tweens,     // tweens::update, coroutines::update
    Propagate,  // global transforms, then cameras
    Physics,    // the overlap pass: areaEntered / areaExited
    Frees,      // queueFree'd nodes leave
    Audio,      // music fades
    Render,     // the renderer's DisplayState, and a transition's effect over it
    SceneChange // end of frame: a pending scene is unloaded and the next one loaded
};
constexpr int FRAME_STAGE_COUNT = 10;
constexpr const char *FRAME_STAGE_NAMES[FRAME_STAGE_COUNT] = {
    "input", "gui", "process", "tweens", "propagate", "physics", "frees", "audio", "render", "scene change"};

// How long each stage of the last frame took, in platform::ticks (raw: converting
// costs a 64-bit division on the DS, so only a reader converts, with
// platform::ticksToMicros).
struct FrameTimes
{
    uint32_t ticks[FRAME_STAGE_COUNT] = {};
    uint32_t operator[](FrameStage stage) const { return ticks[int(stage)]; }
};

namespace app {

[[noreturn]] void run(Node &root);            // a root built in code; never returns
// A scene from data (scene_data.h), on its file's screen; with `otherScene` (two one-screen
// scenes), that one on the other screen. Never returns.
[[noreturn]] void run(const char *sceneName, const char *otherScene = "");

// The two screens' scene trees (scene_stage.h). A node's own tree is node.tree(): its screen's.
SceneStage &stage();
const RenderStats &renderStats(); // as of the last frame
Renderer &renderer();             // its stats; the PC host's monitor gives it an OamOwners record

uint32_t frameCount(); // frames since run() started
int cpuPercent();      // share of the last frame spent before presenting
const FrameTimes &frameTimes(); // the last complete frame's stages

// Frames dropped since run() started: frames whose work took longer than 1/60 s, so the screen
// showed the last picture again (frame_watch.h). On the DS, every second with drops also writes
// a log line saying which stages took the time. The PC host doesn't drop frames.
uint32_t droppedFrames();
// Idle frames (nodes/tree/idle_frames.h) in the last whole second: frames skipped because nothing changed.
int idleFramesLastSecond();
// On the debug text layer (the bottom screen), once a second: each stage's average time, the
// renderer's parts, the slowest frame and the drops. For finding where a frame's time goes on the
// console itself; off by default.
void showFrameTimes(bool on);

// A replay (input_replay.h, `build REPLAY=FILE`): from the first frame, `apply` replaces what the
// console's buttons report, up to `lastFrame`. Meanwhile every second's frame times go to the log;
// at the end the log gets the worst second, which the frame-time overlay then shows.
struct InputReplay
{
    void (*apply)(int frame, input::RawInput &raw) = nullptr;
    int lastFrame = -1;
    const char *name = "";
    // Called once after the last frame; a line to log and show under the times, or nullptr.
    const char *(*ended)() = nullptr;
};
void playReplay(const InputReplay &replay); // before run(), or from another's `ended`
// At the end of this frame: both screens emptied, these scenes loaded as run() loads them, the game's
// random numbers from their start, and `replay` from its first frame, its frame times counted afresh. For a
// list of replays (replay_checks.h). The names must outlive the call.
void startOver(const char *sceneName, const char *otherScene, const InputReplay &replay);
// The frame times since run() or startOver() (frame_watch.h).
const FrameWatch &frameWatch();

} // namespace app
