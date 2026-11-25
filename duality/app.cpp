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
#include "duality/nodes/tree/tween.h"

namespace app {

namespace {
SceneTree tree_;
Renderer renderer_;
DisplayState display_;
uint32_t frames_ = 0;
int cpuPercent_ = 0;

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
    while (true)
    {
        input::RawInput raw;
        platform::pollInput(raw);
        input::update(raw);
        if (input::lidJustClosed() || input::lidJustOpened())
            tree_.notifyLid(input::lidClosed()); // onPaused / onResumed

        tree_.gui().update(tree_.root(), platform::screenLayout()); // focus, taps, ui_accept: Button::pressed
        tree_.process();
        tweens::update();            // after process(), before propagate(): this frame shows them
        tree_.updateTransition();    // a scene transition's next frame (transition.h)
        tree_.propagate();
        tree_.updateCameras(platform::screenLayout()); // the views follow where things are now
        tree_.physics().update(); // areaEntered / areaExited
        tree_.applyFrees();          // queueFree'd nodes leave; pool slots are freed
        audio::update();             // music fades
        if (Node *root = tree_.root()) // the root changes when the scene does
            renderer_.build(*root, platform::screenLayout(), display_);
        tree_.applyTransition(display_, platform::screenLayout()); // over the scene's own effects

        cpuPercent_ = platform::frameTimePercent();
        platform::present(display_);
        // End of the frame: no node code is running. The old scene's screen effects
        // go with it; the new scene's ready() may set its own, so reset first.
        if (tree_.hasPendingSceneChange())
            screen::reset();
        tree_.applySceneChange();
        frames_++;
        // The lid closed this frame: every node has had onPaused() and a frame to
        // act on it. Sleep now, between frames, so no save is cut in half.
        if (input::lidJustClosed() && os::sleepOnLid())
            platform::sleepUntilLidOpens();
    }
}

} // namespace

SceneTree &tree() { return tree_; }
const RenderStats &renderStats() { return renderer_.stats(); }
uint32_t frameCount() { return frames_; }
int cpuPercent() { return cpuPercent_; }

void run(Node &root)
{
    start();
    tree_.setRoot(root); // root and its subtree enter the tree: ready() runs here
    loop();
}

void run(const char *sceneName)
{
    start();
    const SceneData *scene = scenes::find(sceneName);
    DL_ASSERT(scene, "app::run: there is no scene '%s'", sceneName);
    tree_.loadScene(*scene);
    loop();
}

} // namespace app
