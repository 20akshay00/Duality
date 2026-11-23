#include "duality/app.h"

#include "duality/core/input.h"
#include "duality/platform/platform.h"
#include "duality/scene/registry.h"

namespace app {

namespace {
SceneTree tree_;
Renderer renderer_;
DisplayState display_;
uint32_t frames_ = 0;
int cpuPercent_ = 0;
} // namespace

SceneTree &tree() { return tree_; }
const RenderStats &renderStats() { return renderer_.stats(); }
uint32_t frameCount() { return frames_; }
int cpuPercent() { return cpuPercent_; }

void run(Node &root)
{
    platform::init();    // hardware first: textures upload as sprites enter the tree
    registry::verify();  // duplicate type/property IDs stop here, with names
    tree_.setRoot(root); // root and its subtree enter the tree: ready() runs here

    while (true)
    {
        input::RawInput raw;
        platform::pollInput(raw);
        input::update(raw);

        tree_.process();
        tree_.propagate();
        renderer_.build(root, platform::screenLayout(), display_);

        cpuPercent_ = platform::frameTimePercent();
        platform::present(display_);
        frames_++;
    }
}

} // namespace app
