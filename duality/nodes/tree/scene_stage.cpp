#include "duality/nodes/tree/scene_stage.h"

#include "duality/core/assert.h"
#include "duality/render/screen_effects.h"

namespace {
const char *screenName(Screen s) { return s == Screen::Top ? "top" : "bottom"; }
} // namespace

SceneStage::SceneStage()
{
    BumpAllocator::shareBlock(sceneLow_, sceneHigh_);
    for (int e = 0; e < SCREEN_COUNT; e++)
    {
        trees_[e].engine_ = Screen(e);
        trees_[e].stage_ = this;
    }
    trees_[0].gui().pairWith(trees_[1].gui()); // one focused control across both
}

SceneStage::~SceneStage() = default; // each tree unloads its scene

const SceneTree *SceneStage::dualTree() const
{
    const SceneTree &t = trees_[0];
    return t.root() && !t.singleScreen() ? &t : nullptr;
}

SceneTree &SceneStage::tree(Screen screen) { return dualTree() ? trees_[0] : trees_[engineOn(screen)]; }

Screen SceneStage::screenOf(const SceneTree &tree) const
{
    if (&tree == dualTree())
        return Screen::Top;
    const bool main = &tree == &trees_[0];
    return main == !mainOnBottom_ ? Screen::Top : Screen::Bottom;
}

void SceneStage::changeScene(const char *name, Screen screen, const Transition &transition)
{
    const SceneData *scene = scenes::find(name);
    DL_ASSERT(scene, "changeScene: there is no scene '%s'", name);
    changeScene(*scene, screen, transition);
}

void SceneStage::changeScene(const char *name, const Transition &transition)
{
    const SceneData *scene = scenes::find(name);
    DL_ASSERT(scene, "changeScene: there is no scene '%s'", name);
    changeScene(*scene, sceneSettings(*scene).screen, transition);
}

void SceneStage::changeScene(const SceneData &scene, Screen screen, const Transition &transition)
{
    if (sceneSettings(scene).layout == SceneLayout::Dual)
    {
        trees_[0].request(scene, transition, true); // the other tree is emptied when it loads
        return;
    }
    const int e = engineOn(screen);
    // A Dual scene (in the first tree) shows on both screens: replacing it from the second
    // empties the first. (Replaced from the first, the second is empty already.)
    trees_[e].request(scene, transition, e == 1 && dualTree());
}

void SceneStage::loadScene(const SceneData &scene)
{
    const SceneSettings settings = sceneSettings(scene);
    if (settings.layout == SceneLayout::Dual)
    {
        trees_[1].unload();
        mainOnBottom_ = false;
        trees_[0].loadScene(scene);
        return;
    }
    const int e = engineOn(settings.screen);
    if (dualTree())
        trees_[0].unload();
    trees_[e].loadScene(scene);
}

void SceneStage::moveScene(Screen from, Screen to)
{
    if (from == to)
        return;
    const SceneTree &t = trees_[engineOn(from)];
    DL_ASSERT(t.root() && t.singleScreen(), "moveScene: there is no one-screen (Single) scene on the %s screen",
              screenName(from));
    unloadPending_ = engineOn(to);
    swapPending_ = true;
}

void SceneStage::swapScreens() { swapPending_ = !swapPending_; }

bool SceneStage::hasPendingChange() const
{
    return trees_[0].hasPendingSceneChange() || trees_[1].hasPendingSceneChange() || swapPending_ ||
           unloadPending_ >= 0;
}

void SceneStage::applyChanges()
{
    const bool loadedFirst = trees_[0].applySceneChange();
    trees_[1].applySceneChange();
    if (loadedFirst && dualTree())
        mainOnBottom_ = false; // a Dual scene arrives the right way up
    if (unloadPending_ >= 0)
    {
        SceneTree &displaced = trees_[unloadPending_];
        displaced.cancelRequest();
        displaced.unload();
        screen::reset(Screen(unloadPending_));
        unloadPending_ = -1;
    }
    if (swapPending_)
        mainOnBottom_ = !mainOnBottom_;
    swapPending_ = false;
}

void SceneStage::emptyOtherThan(SceneTree &tree)
{
    SceneTree &other = &tree == &trees_[0] ? trees_[1] : trees_[0];
    other.cancelRequest();
    other.unload();
}

void SceneStage::unload()
{
    for (SceneTree &t : trees_)
    {
        t.cancelRequest();
        t.unload();
    }
}
