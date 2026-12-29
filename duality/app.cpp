#include "duality/app.h"

#include "duality/audio/audio.h"
#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/core/input/player_input.h"
#include "duality/core/random.h"
#include "duality/core/navigation/navigation_cost.h"
#include "duality/frame_watch.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/lockstep/input_exchange.h" // NO_FRAME
#include "duality/nodes/lockstep/lockstep_loop.h"
#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/tween.h"
#include "duality/platform/os.h"
#include "duality/platform/platform.h"
#include "duality/render/2d/screen_effects.h"
#include "duality/render/text/debug_text.h"
#include "duality/render/textures/live_camera.h"
#include "duality/translation/string_table.h"

namespace app {

namespace {
SceneStage stage_;
Renderer renderer_;
DisplayState display_;
uint32_t frames_ = 0;
int idleThisSecond_ = 0, idleLastSecond_ = 0; // idle frames, counted per 60 VBlanks
int cpuPercent_ = 0;
FrameTimes frameTimes_;
FrameWatch watch_;
bool showTimes_ = false, shownTimes_ = false;
InputReplay replay_; // apply == nullptr: no replay
int replayFrame_ = 0;
bool replayEnded_ = false;
// Path finding over the whole run (not just the worst second), for the overlay's "nav" row (G12a's
// measurement of a unit's cost). Only frames that did work count: a frame with none once timed 1162 us
// in melonDS, so something outside the search can land in the window. That only ever adds time, so the
// best rate (over frames with enough work to time) is the search's own cost.
NavigationCost navigationWorst_, navigationTotal_;
uint32_t navigationBestNsPerUnit_ = 0;
constexpr uint32_t NAV_RATE_MIN_UNITS = 32;

// The overlay (showFrameTimes): rows 0.. of the debug layer.
constexpr int OVERLAY_ROWS = FRAME_STAGE_COUNT + 10;

void drawFrameTimes(const FrameWatch::Second &s, const char *title)
{
    int row = 0;
    debug::printAt(row++, 0, "%-11s %2d dropped       ", title, s.dropped);
    for (int i = 0; i < FRAME_STAGE_COUNT; i++)
        debug::printAt(row++, 0, " %-12s %6u        ", FRAME_STAGE_NAMES[i], unsigned(s.stageMicros[i]));
    debug::printAt(row++, 0, " render: img %u spr %u      ", unsigned(s.imageMicros), unsigned(s.spriteMicros));
    debug::printAt(row++, 0, "         txt %u lin %u      ", unsigned(s.textMicros), unsigned(s.lineMicros));
    debug::printAt(row++, 0, "slowest %6u               ", unsigned(s.slowestMicros));
    // The CPU's time a second, idle frames included (idle_frames.h): what idle frames save.
    debug::printAt(row++, 0, "busy %uus/s idle %d     ", unsigned(s.busyMicros), s.idle);
    // The 3D list's send: the hardware's time while the CPU waits for VBlank (platform.h).
    debug::printAt(row++, 0, "3d send %u max %u          ", unsigned(s.geometrySendMicros),
                   unsigned(s.slowestGeometrySendMicros));
    // Path finding since the start, frames with work only: the slowest (us, units), then ns per unit
    // on average and at best.
    const uint32_t units = navigationTotal_.units;
    const uint32_t nsPerUnit = units ? uint32_t(uint64_t(platform::ticksToMicros(navigationTotal_.ticks)) * 1000 / units) : 0;
    debug::printAt(row++, 0, "nav %uus %uu %u/%uns     ", unsigned(platform::ticksToMicros(navigationWorst_.ticks)),
                   unsigned(navigationWorst_.units), unsigned(nsPerUnit), unsigned(navigationBestNsPerUnit_));
    // The slowest single frame since the start (a scene change's hitch), and its two longest stages.
    const FrameWatch::Frame worst = watch_.worstFrame();
    debug::printAt(row++, 0, "worst frame %6u f%-6u    ", unsigned(worst.micros), unsigned(worst.number));
    int longest[2] = {-1, -1};
    for (int i = 0; i < FRAME_STAGE_COUNT; i++)
        if (longest[0] < 0 || worst.stageMicros[i] > worst.stageMicros[longest[0]])
            longest[1] = longest[0], longest[0] = i;
        else if (longest[1] < 0 || worst.stageMicros[i] > worst.stageMicros[longest[1]])
            longest[1] = i;
    for (int stage : longest)
        debug::printAt(row++, 0, " %-12s %6u        ", FRAME_STAGE_NAMES[stage], unsigned(worst.stageMicros[stage]));
}

// Whether input keeps this frame awake (idle frames): a button or the stylus held, or let go since the
// last VBlank, the lid moved, the DSi's power button pressed (skipped, its frame would lose the game's
// onPowerButton() save), the microphone in use.
bool inputActive(const input::RawInput &raw, const input::RawInput &last)
{
    return raw.buttons != 0 || raw.touching || last.buttons != 0 || last.touching || raw.lidClosed != last.lidClosed ||
           raw.powerPressed != last.powerPressed || input::micWanted() || audio::recording();
}

// The end of a frame in a game several consoles play (nodes/lockstep/local_play.h), and the scene the
// host started. Before the stage's scene changes, which load it.
void finishLocalPlayFrame(LockstepLoop &play, bool inLockstep)
{
    if (inLockstep && play.playing()) // a script may have left during the frame
        play.endFrame(stage_.tree(Engine::Main).root(), stage_.tree(Engine::Sub).root());
    if (const char *name = play.sceneToLoad())
    {
        const SceneData *scene = scenes::find(name);
        DL_ASSERT(scene, "local play: this console has no scene '%s'", name);
        stage_.unload(); // both screens: what was on them may differ between consoles
        stage_.changeScene(*scene, sceneSettings(*scene).screen);
        play.beginLoading();
    }
}

void clearFrameTimes()
{
    for (int row = 0; row < OVERLAY_ROWS; row++)
        debug::printAt(row, 0, "                              ");
}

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
    // The game's generator (weighted tables' pick()) from the clock, so each play differs; a replay
    // keeps the fixed seed, so it draws the same each run.
    if (!replay_.apply && !platform::replaying())
    {
        const os::DateTime t = os::now();
        const uint64_t seconds = ((((uint64_t(t.year) * 12 + uint64_t(t.month)) * 31 + uint64_t(t.day)) * 24 +
                                   uint64_t(t.hour)) * 60 + uint64_t(t.minute)) * 60 + uint64_t(t.second);
        Random::game().reseed(seconds ^ platform::ticks());
    }
    audio::init();      // the soundbank to Maxmod (if the game has sounds)
    debug_text::init(); // the debug font's tiles
    translation::init(); // the strings in the console's language (if the game has strings.csv)
    registry::verify(); // duplicate type/property/texture IDs stop here, with names
}

// run()'s scenes, one for each screen or one alone.
void loadStartScenes(const char *sceneName, const char *otherScene)
{
    const SceneData *scene = scenes::find(sceneName);
    DL_ASSERT(scene, "app::run: there is no scene '%s'", sceneName);
    stage_.loadScene(*scene); // a Single scene on its file's screen
    if (otherScene && *otherScene)
    {
        const SceneData *other = scenes::find(otherScene);
        DL_ASSERT(other, "app::run: there is no scene '%s'", otherScene);
        const bool bothSingle = sceneSettings(*scene).layout == SceneLayout::Single &&
                                sceneSettings(*other).layout == SceneLayout::Single;
        DL_ASSERT(bothSingle,
                  "app::run: a start scene for each screen needs two one-screen scenes (\"layout\": \"Single\"): "
                  "'%s' and '%s'", sceneName, otherScene);
        const Screen screen = sceneSettings(*scene).screen == Screen::Top ? Screen::Bottom : Screen::Top;
        stage_.loadScene(*other, screen);
    }
}

// startOver's request, carried out between two frames.
const char *nextScene_ = nullptr, *nextOther_ = nullptr;

void applyStartOver()
{
    audio::stopMusic();
    stage_.unload();
    pausing::reset();
    Random::game() = Random();
    loadStartScenes(nextScene_, nextOther_);
    nextScene_ = nullptr;
    replayFrame_ = 0;
    replayEnded_ = false;
    watch_ = FrameWatch();
    navigationWorst_ = navigationTotal_ = {};
    navigationBestNsPerUnit_ = 0;
    showTimes_ = false;
    clearFrameTimes();
    idle_frames::requestFrame();
}

[[noreturn]] void loop()
{
    FrameTimes times; // this frame's, published to frameTimes_ when it's complete
    input::RawInput lastRaw;
    while (true)
    {
        const uint32_t loopStart = platform::ticks();
        StageClock clock(times);
        input::RawInput raw;
        platform::setMicActive(input::micWanted() || audio::recording()); // only while it's used
        if (camera::update())
            idle_frames::requestFrame(); // it has a new picture to show
        platform::pollInput(raw);
        if (replay_.apply && replayFrame_ <= replay_.lastFrame)
            replay_.apply(replayFrame_++, raw);
        // A game several consoles play: another console's input may still be on its way. Then the picture
        // stays, and input::update waits too, so what was pressed meanwhile isn't lost.
        if (LockstepLoop *play = LockstepLoop::active())
        {
            play->receive();
            DL_ASSERT(play->outOfStepFrame() == lockstep::NO_FRAME,
                      "local play: the consoles' games differ at frame %u (player %d's from the host's)",
                      unsigned(play->outOfStepFrame()), play->outOfStepPlayer());
            if (play->waiting())
            {
                play->send();
                audio::update();
                platform::presentIdle(); // not told to watch_: it counts as a dropped frame
                continue;
            }
            idle_frames::requestFrame(); // every console runs the same frames
        }
        input::update(raw);
        const bool inLockstep = LockstepLoop::active() && LockstepLoop::active()->playing();
        if (inLockstep)
            LockstepLoop::active()->beginFrame(input::thisConsolesInput());
        if (LockstepLoop *play = LockstepLoop::active())
            play->send(); // before the frame runs: after it, each console's input would reach the others a frame later
        const bool active = inputActive(raw, lastRaw);
        lastRaw = raw;
        if (platform::needsEveryFrame())
            idle_frames::requestFrame();
        pausing::beginFrame(); // which nodes run; it may ask for this frame, so before the next line
        const bool run = idle_frames::beginFrame(active);
        idleThisSecond_ += !run;
        if (idle_frames::frame() % 60 == 0)
        {
            idleLastSecond_ = idleThisSecond_;
            idleThisSecond_ = 0;
        }
        if (!run)
        {
            // An idle frame (nodes/tree/idle_frames.h): the same picture again. Audio still runs: the
            // streamed song's next blocks are read from the ROM here, and fades go on.
            audio::update();
            if (audio::needsFrame()) // a player's `finished`, or a new effects volume
                idle_frames::requestFrame();
            frameTimes_ = {}; // no stage ran (the PC monitor's Time tab)
            const uint32_t idleTicks = platform::ticks() - loopStart;
            platform::presentIdle();
            watch_.idleFrame(platform::vblankCount(), idleTicks);
            continue;
        }
        translation::applyLanguageChange(); // one asked for last frame: from here on, all text is the new language's
        // Each pass runs over both screens' trees (scene_stage.h).
        const ScreenLayout &base = platform::screenLayout();
        // (In lockstep the lid does nothing: onLidClosed on one console alone would make its game differ, and
        // asleep it would lose the others.)
        if (!inLockstep && (input::lidJustClosed() || input::lidJustOpened()))
            stage_.notifyLid(input::lidClosed()); // onLidClosed / onLidOpened
        if (input::powerButtonJustPressed())
        {
            stage_.notifyPowerButton(); // onPowerButton: the game saves
            debug::log("power button: every node has had onPowerButton()");
        }
        clock.lap(FrameStage::Input);

        stage_.updateGui(base); // focus, taps, ui_accept: Button::pressed
        clock.lap(FrameStage::Gui);
        stage_.process();
        clock.lap(FrameStage::Process);
        if (const NavigationCost nav = navigationFrameCost; nav.units > 0)
        {
            if (nav.ticks > navigationWorst_.ticks)
                navigationWorst_ = nav;
            navigationTotal_.ticks += nav.ticks;
            navigationTotal_.units += nav.units;
            if (nav.units >= NAV_RATE_MIN_UNITS) // ticks of a frame's search: well under 2^32 / 1000
            {
                const uint32_t rate = platform::ticksToMicros(nav.ticks * 1000) / nav.units;
                if (navigationBestNsPerUnit_ == 0 || rate < navigationBestNsPerUnit_)
                    navigationBestNsPerUnit_ = rate;
            }
        }
        navigationFrameCost = {};
        tweens::update(); // after process(), before propagate(): this frame shows them
        coroutines::update(); // the frame waits that are due
        clock.lap(FrameStage::Tweens);
        stage_.updateTransitions(); // the scenes' transitions and a move's or swap's (transition.h)
        clock.lap(FrameStage::Process);
        stage_.propagate(base); // global transforms, then the cameras follow
        clock.lap(FrameStage::Propagate);
        stage_.updatePhysics(); // areaEntered / areaExited, screenEntered / screenExited
        clock.lap(FrameStage::Physics);
        stage_.applyFrees(); // queueFree'd nodes leave; pool slots are freed
        clock.lap(FrameStage::Frees);
        audio::update(); // music fades
        if (audio::needsFrame())
            idle_frames::requestFrame();
        clock.lap(FrameStage::Audio);
        stage_.render(renderer_, base, display_);
        clock.lap(FrameStage::Render);

        cpuPercent_ = platform::frameTimePercent();
        platform::present(display_);
        const uint32_t vblanks = platform::vblankCount();
        clock.skip();
        if (LockstepLoop *play = LockstepLoop::active())
            finishLocalPlayFrame(*play, inLockstep);
        stage_.applyChanges(); // end of the frame: scene changes, moves and swaps
        if (LockstepLoop *play = LockstepLoop::active(); play && play->sceneToLoad())
            play->sceneLoaded();
        clock.lap(FrameStage::SceneChange);
        frameTimes_ = times;
        frames_++;
        if (watch_.frame(vblanks, times, renderer_.stats(), platform::geometrySendTicks()))
        {
            char line[200];
            if (watch_.describe(line, sizeof line) > 0)
                debug::log("%s", line);
            const FrameWatch::Second &second = watch_.lastSecond();
            uint32_t meanMicros = 0;
            for (uint32_t stage : second.stageMicros)
                meanMicros += stage;
            platform::reportFrameSecond(second.frames, second.dropped, meanMicros, second.slowestMicros);
            if (replay_.apply && !replayEnded_)
            {
                FrameWatch::summarize(second, line, sizeof line);
                debug::log("replay %s, frame %d: %s", replay_.name, replayFrame_, line);
            }
            if (showTimes_)
                drawFrameTimes(replayEnded_ ? watch_.worstSecond() : second,
                               replayEnded_ ? "worst (us)" : "frame (us)");
        }
        if (replay_.apply && !replayEnded_ && replayFrame_ > replay_.lastFrame)
        {
            replayEnded_ = true; // from here the console's own buttons
            char line[200];
            FrameWatch::summarize(watch_.worstSecond(), line, sizeof line);
            debug::log("replay %s ended; worst second: %s", replay_.name, line);
            FrameWatch::summarize(watch_.worstFrame(), line, sizeof line);
            debug::log("replay %s: %s", replay_.name, line);
            showTimes_ = true;
            drawFrameTimes(watch_.worstSecond(), "worst (us)");
            if (const char *result = replay_.ended ? replay_.ended() : nullptr)
            {
                debug::log("%s", result);
                debug::printAt(OVERLAY_ROWS + 1, 0, "%s", result);
            }
        }
        if (nextScene_)
            applyStartOver();
        if (shownTimes_ && !showTimes_)
            clearFrameTimes();
        shownTimes_ = showTimes_;
        // The lid closed this frame: every node has had onLidClosed() and a frame to
        // act on it. Sleep now, between frames, so no save is cut in half.
        if (!inLockstep && input::lidJustClosed() && os::sleepOnLid())
        {
            camera::sleep(); // asleep, its next picture would go into memory nobody watches
            platform::sleepUntilLidOpens();
        }
        // The power button was pressed this frame: every node has had onPowerButton() and its
        // saves are written. Now the console may reset or turn off.
        if (input::powerButtonJustPressed())
            platform::powerButtonHandled();
    }
}

} // namespace

SceneStage &stage() { return stage_; }
const RenderStats &renderStats() { return renderer_.stats(); }
Renderer &renderer() { return renderer_; }
uint32_t frameCount() { return frames_; }
int cpuPercent() { return cpuPercent_; }
uint32_t droppedFrames() { return watch_.dropped(); }
int idleFramesLastSecond() { return idleLastSecond_; }
void showFrameTimes(bool on) { showTimes_ = on; }
void playReplay(const InputReplay &replay)
{
    replay_ = replay;
    replayFrame_ = 0;
    replayEnded_ = false;
}
void startOver(const char *sceneName, const char *otherScene, const InputReplay &replay)
{
    playReplay(replay);
    nextScene_ = sceneName;
    nextOther_ = otherScene;
}
const FrameWatch &frameWatch() { return watch_; }
const FrameTimes &frameTimes() { return frameTimes_; }

void run(Node &root)
{
    start();
    stage_.tree(Engine::Main).setRoot(root); // root and its subtree enter the tree: ready() runs here
    loop();
}

void run(const char *sceneName, const char *otherScene)
{
    if (!sceneName || !*sceneName)
    {
        // A game with no scenes yet (a new one): it runs, with empty screens, until it has one.
        debug::log("app::run: the game has no scenes yet");
        static Node empty;
        run(empty);
    }
    start();
    loadStartScenes(sceneName, otherScene);
    loop();
}

} // namespace app
