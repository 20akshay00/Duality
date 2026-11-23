#include "duality/app.h"

#include "duality/core/input.h"
#include "duality/platform/platform.h"

namespace app {

namespace {
SceneTree tree_;
uint32_t frames_ = 0;
int cpuPercent_ = 0;
} // namespace

SceneTree &tree() { return tree_; }
uint32_t frameCount() { return frames_; }
int cpuPercent() { return cpuPercent_; }

void run(Node &root)
{
    tree_.setRoot(root); // root and its subtree enter the tree: ready() runs here

    while (true)
    {
        input::RawInput raw;
        platform::pollInput(raw);
        input::update(raw);

        tree_.process();
        tree_.propagate();

        cpuPercent_ = platform::frameTimePercent();
        platform::waitForVBlank();
        frames_++;
    }
}

} // namespace app
