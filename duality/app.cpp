#include "duality/app.h"

#include "duality/audio/audio.h"
#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/platform/os.h"
#include "duality/platform/platform.h"
#include "duality/render/debug_text.h"
#include "duality/render/screen_effects.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/tree/tween.h"

namespace app {

namespace {
SceneStage stage_;
Renderer renderer_;
DisplayState display_;
uint32_t frames_ = 0;
int cpuPercent_ = 0;
FrameTimes frameTimes_;

// Times the stages of one frame: each lap() adds the time since the last lap to
// the stage that just ran (a stage may run in two parts).
class StageClock
{
public:
    explicit StageClock(FrameTimes &out) : out_(out), last_(platform::ticks()) { out_ = {}; }
    void lap(FrameStage stage)
    {
        const uint32_t now = platform::ticks();
        out_.ticks[int(stage)] += now - last_; // unsigned: wraps correctly
        last_ = now;
    }
    void skip() { last_ = platform::ticks(); } // time not belonging to any stage (present)

private:
    FrameTimes &out_;
    uint32_t last_;
};

void start()
{
    platform::init();   // hardware first: textures upload as sprites enter the tree
    os::init();         // the console's settings (the owner's name, language)
    audio::init();      // the soundbank to Maxmod (if the game has sounds)
    debug_text::init(); // the debug font's tiles
    registry::verify(); // duplicate type/property/texture IDs stop here, with names
}

[[noreturn]] void loop()
{
    FrameTimes times; // this frame's, published to frameTimes_ when it's complete
    while (true)
    {
        StageClock clock(times);
        input::RawInput raw;
        platform::pollInput(raw);
        input::update(raw);
        // Both screens' trees (scene_stage.h), each pass over the first, then the second.
        SceneTree *trees = stage_.trees();
        const ScreenLayout &base = platform::screenLayout();
        if (input::lidJustClosed() || input::lidJustOpened())
            for (int t = 0; t < SCREEN_COUNT; t++)
                trees[t].notifyLid(input::lidClosed()); // onPaused / onResumed
        clock.lap(FrameStage::Input);

        // The stylus goes to the tree showing the bottom screen, in its engine's world.
        const SceneTree &touched = stage_.tree(Screen::Bottom);
        const int touchEngine = stage_.mainOnBottom() ? 0 : 1;
        for (int t = 0; t < SCREEN_COUNT; t++) // focus, taps, ui_accept: Button::pressed
            trees[t].gui().update(trees[t].root(), trees[t].layoutFor(base), &trees[t] == &touched ? touchEngine : -1);
        clock.lap(FrameStage::Gui);
        for (int t = 0; t < SCREEN_COUNT; t++)
            trees[t].process();
        clock.lap(FrameStage::Process);
        tweens::update(); // after process(), before propagate(): this frame shows them
        clock.lap(FrameStage::Tweens);
        for (int t = 0; t < SCREEN_COUNT; t++)
            trees[t].updateTransition(); // a scene transition's next frame (transition.h)
        clock.lap(FrameStage::Process);
        for (int t = 0; t < SCREEN_COUNT; t++)
        {
            trees[t].propagate();
            trees[t].updateCameras(trees[t].layoutFor(base)); // the views follow where things are now
        }
        clock.lap(FrameStage::Propagate);
        for (int t = 0; t < SCREEN_COUNT; t++)
            trees[t].physics().update(); // areaEntered / areaExited
        clock.lap(FrameStage::Physics);
        for (int t = 0; t < SCREEN_COUNT; t++)
            trees[t].applyFrees(); // queueFree'd nodes leave; pool slots are freed
        clock.lap(FrameStage::Frees);
        audio::update(); // music fades
        clock.lap(FrameStage::Audio);
        renderer_.beginFrame();
        uint8_t drawn = 0;
        for (int t = 0; t < SCREEN_COUNT; t++)
            if (Node *root = trees[t].root()) // the root changes when the scene does
            {
                renderer_.build(*root, trees[t].layoutFor(base), display_, Screens(trees[t].drawnScreens()));
                drawn |= trees[t].drawnScreens();
            }
        for (int s = 0; s < SCREEN_COUNT; s++)
            if (!(drawn & (1 << s)))
                renderer_.clear(Screen(s), base, display_); // no scene on it
        for (int t = 0; t < SCREEN_COUNT; t++)
            trees[t].applyTransition(display_, trees[t].layoutFor(base)); // over the scene's own effects
        display_.mainOnBottom = stage_.mainOnBottom();
        clock.lap(FrameStage::Render);

        cpuPercent_ = platform::frameTimePercent();
        platform::present(display_);
        clock.skip();
        stage_.applyChanges(); // end of the frame: scene changes, moves and swaps
        clock.lap(FrameStage::SceneChange);
        frameTimes_ = times;
        frames_++;
        // The lid closed this frame: every node has had onPaused() and a frame to
        // act on it. Sleep now, between frames, so no save is cut in half.
        if (input::lidJustClosed() && os::sleepOnLid())
            platform::sleepUntilLidOpens();
    }
}

} // namespace

SceneStage &stage() { return stage_; }
SceneTree &tree() { return stage_.tree(Screen::Top); }
const RenderStats &renderStats() { return renderer_.stats(); }
Renderer &renderer() { return renderer_; }
uint32_t frameCount() { return frames_; }
int cpuPercent() { return cpuPercent_; }
const FrameTimes &frameTimes() { return frameTimes_; }

void run(Node &root)
{
    start();
    stage_.trees()[0].setRoot(root); // root and its subtree enter the tree: ready() runs here
    loop();
}

void run(const char *sceneName)
{
    start();
    const SceneData *scene = scenes::find(sceneName);
    DL_ASSERT(scene, "app::run: there is no scene '%s'", sceneName);
    stage_.loadScene(*scene); // a Single scene on its file's screen
    loop();
}

} // namespace app
