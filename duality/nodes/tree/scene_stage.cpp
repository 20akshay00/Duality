#include "duality/nodes/tree/scene_stage.h"

#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/sub_viewport.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/render/2d/screen_effects.h"
#include "duality/render/textures/screen_plan_change.h"

namespace {

const char *screenName(Screen s) { return s == Screen::Top ? "top" : "bottom"; }

bool isCut(const Transition &t) { return t.kind == Transition::Kind::Cut || t.outFrames == 0; }

bool isDual(const SceneData &scene) { return sceneSettings(scene).layout == SceneLayout::Dual; }

} // namespace

SceneStage::SceneStage()
{
    BumpAllocator::shareBlock(sceneMain_, sceneSub_);
    particlePool_.init(particleStore_, DL_PARTICLES);
    trees_[0].gui().pairWith(trees_[1].gui()); // one focused control across both
}

// --- Screens and trees ----------------------------------------------------------------------

const SceneTree *SceneStage::dualTree() const
{
    const SceneTree &t = tree(Engine::Main);
    return t.root() && !t.singleScreen() ? &t : nullptr;
}

SceneTree &SceneStage::tree(Screen screen) { return dualTree() ? tree(Engine::Main) : tree(engineOn(screen)); }

Screen SceneStage::screenOf(const SceneTree &tree) const
{
    return &tree == dualTree() ? Screen::Top : screenOf(tree.engine());
}

// --- Requests ---------------------------------------------------------------------------------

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

void SceneStage::changeScenes(const char *top, const char *bottom, const Transition &transition)
{
    const SceneData *t = scenes::find(top), *b = scenes::find(bottom);
    DL_ASSERT(t && b, "changeScenes: there is no scene '%s'", t ? bottom : top);
    DL_ASSERT(!isDual(*t) && !isDual(*b),
              "changeScenes: '%s' and '%s' must both be one-screen (\"layout\": \"Single\") scenes", top, bottom);
    changeScene(*t, Screen::Top, transition);
    changeScene(*b, Screen::Bottom, transition);
}

void SceneStage::changeScene(const SceneData &scene, Screen screen, const Transition &transition)
{
    // A Dual scene always goes into the main engine's tree; a Single one into the tree of
    // the engine driving its screen. (Emptying the other tree waits for the load.)
    tree(isDual(scene) ? Engine::Main : engineOn(screen)).requestScene(scene, transition);
}

void SceneStage::moveScene(Screen from, Screen to, const Transition &transition)
{
    if (from == to)
        return;
    const SceneTree &t = tree(engineOn(from));
    DL_ASSERT(t.root() && t.singleScreen(), "moveScene: there is no one-screen (Single) scene on the %s screen",
              screenName(from));
    const EngineSwap swap{true, engineOn(to)};
    if (isCut(transition))
    {
        pendingSwap_ = swap;
        pendingTransition_ = transition;
    }
    else if (!closing() && transition_.start(transition)) // during another's "out": the first wins
        targetSwap_ = swap;
}

void SceneStage::swapScreens(const Transition &transition)
{
    if (isCut(transition))
    {
        pendingSwap_ = EngineSwap{true, std::nullopt};
        pendingTransition_ = transition;
    }
    else if (!closing() && transition_.start(transition))
        targetSwap_ = EngineSwap{true, std::nullopt};
}

void SceneStage::setVramRecipe(const VramRecipe *recipe, const Transition &transition)
{
    const RecipeChange change{true, recipe == nullptr, recipe ? *recipe : VramRecipe{}};
    if (isCut(transition))
    {
        pendingRecipe_ = change;
        pendingTransition_ = transition;
    }
    else if (!closing() && transition_.start(transition)) // during another's "out": the first wins
        targetRecipe_ = change;
}

void SceneStage::applyRecipeChange()
{
    if (!pendingRecipe_.requested)
        return;
    const SceneData *scene = tree(Engine::Main).currentScene();
    const VramRecipe recipe = !pendingRecipe_.scenesOwn ? pendingRecipe_.recipe
                              : scene                   ? sceneSettings(*scene).recipe
                                                        : VramRecipe::twoD();
    screen_plan::change(recipe, screen_plan::current(Engine::Main), screen_plan::current(Engine::Sub));
    pendingRecipe_ = RecipeChange{};
    transition_.beginIn(pendingTransition_);
    pendingTransition_ = {};
}

void SceneStage::loadScene(const SceneData &scene) { loadScene(scene, sceneSettings(scene).screen); }

void SceneStage::loadScene(const SceneData &scene, Screen screen)
{
    SceneTree &t = tree(isDual(scene) ? Engine::Main : engineOn(screen));
    if (isDual(scene))
        mainOnBottom_ = false; // a Dual scene arrives the right way up
    makeRoomFor(t, scene);
    t.loadScene(scene);
}

void SceneStage::unload()
{
    for (SceneTree &t : trees_)
    {
        t.cancelRequest();
        t.unload();
    }
    transition_.cancel();
    pendingSwap_ = targetSwap_ = EngineSwap{};
    pendingRecipe_ = targetRecipe_ = RecipeChange{};
}

void SceneStage::makeRoomFor(SceneTree &tree, const SceneData &incoming)
{
    SceneTree &other = &tree == &trees_[0] ? trees_[1] : trees_[0];
    if (!isDual(incoming) && dualTree() != &other)
        return; // two Single scenes: each keeps its own
    other.cancelRequest();
    other.unload(); // first: its end of scene memory is free for the incoming scene
}

// --- The frame's passes -----------------------------------------------------------------------

template <class Pass>
void SceneStage::withInputOf(Pass pass)
{
    for (SceneTree &t : trees_)
    {
        input::setMuted(mutesInput(t));
        pass(t);
    }
    input::setMuted(false);
}

void SceneStage::notifyLid(bool closed)
{
    for (SceneTree &t : trees_)
        t.notifyLid(closed); // the lid isn't muted: it isn't a game input
}

void SceneStage::notifyPowerButton()
{
    for (SceneTree &t : trees_)
        t.notifyPowerButton(); // not muted either: a transition mustn't cost the save
}

void SceneStage::updateGui(const ScreenLayout &base)
{
    const SceneTree &touched = tree(Screen::Bottom);
    const Engine touchedEngine = engineOn(Screen::Bottom);
    withInputOf([&](SceneTree &t) {
        t.gui().update(t.root(), t.layoutFor(base),
                       &t == &touched ? std::optional<Engine>(touchedEngine) : std::nullopt);
    });
}

void SceneStage::process()
{
    // Multipass: a list draws the left half on one frame and, unchanged, the right half on the next (the
    // platform joins them); the 3D nodes and raw users see only the first frame of a pair.
    const CaptureBanks &capture = screen_plan::vram().capture;
    half_ = !capture.multipass() ? ScreenHalf::Whole : half_ == ScreenHalf::Left ? ScreenHalf::Right : ScreenHalf::Left;
    if (half_ != ScreenHalf::Right)
    {
        geometry_.clear(); // the 3D nodes and raw users add this frame's commands
        rawThreeDUsed_ = false; // and ask for the raw registers again
    }
    // Dual-screen 3D: the engines' trees take turns at the one 3D engine (the platform shows each
    // picture on its own screen: its own frame live or line by line, the other from the capture).
    const bool dual = capture.dualScreen();
    threeDEngine_ = !dual ? Engine::Main : threeDEngine_ == Engine::Main ? Engine::Sub : Engine::Main;
    withInputOf([](SceneTree &t) { t.process(); });
}

void SceneStage::updateTransitions()
{
    for (SceneTree &t : trees_)
        t.updateTransition();
    if (transition_.step() && (targetSwap_.requested || targetRecipe_.requested)) // covered: at the end of this frame
    {
        pendingSwap_ = targetSwap_;
        pendingRecipe_ = targetRecipe_;
        pendingTransition_ = transition_.transition();
        targetSwap_ = EngineSwap{};
        targetRecipe_ = RecipeChange{};
    }
}

void SceneStage::propagate(const ScreenLayout &base)
{
    for (SceneTree &t : trees_)
    {
        t.propagate();
        t.updateCameras(t.layoutFor(base)); // the views follow where things are now
    }
}

void SceneStage::updatePhysics()
{
    for (SceneTree &t : trees_)
    {
        t.physics().update();
        t.physics3d().update();
        t.updateScreenNotifiers();
    }
}

void SceneStage::applyFrees()
{
    for (SceneTree &t : trees_)
        t.applyFrees();
}

renderer_3d::Frame3D SceneStage::build3D(Node &root, ThreeDState &out)
{
    const CaptureBanks &capture = screen_plan::vram().capture;
    renderer_3d::ViewportTextures viewports;
    if (const SceneTree *tree = root.tree(); !tree || tree->subViewports() > 0)
        viewports = renderer_3d::collectViewports(root, capture.viewports() ? capture.viewportSlot : -1);
    int chosen = -1;
    if (capture.viewports() && !viewportFrame_ && viewports.count > 0)
        for (int k = 0; k < viewports.count && chosen < 0; k++)
        {
            const int i = (nextViewport_ + k) % viewports.count;
            if (viewports.viewports[i]->wantsPicture() && viewports.viewports[i]->camera())
                chosen = i;
        }
    viewportFrame_ = chosen >= 0;
    if (chosen < 0)
        return renderer_3d::build(root, geometry_, out, nullptr, callOwners_, &viewports);
    nextViewport_ = chosen + 1;
    SubViewport &viewport = *viewports.viewports[chosen];
    const Camera3D &camera = *viewport.camera();
    renderer_3d::ViewPoint view;
    view.transform = camera.globalTransform();
    view.projection = camera.cameraProjection(fx12(1));
    view.orthographic = camera.projection == CameraProjection::Orthogonal;
    view.zNear = camera.zNear;
    view.zFar = camera.zFar;
    view.size = VIEWPORT_SIZE;
    viewport.pictureDrawn();
    out.viewport = int8_t(chosen);
    return renderer_3d::build(root, geometry_, out, &view, callOwners_, &viewports);
}

void SceneStage::render(Renderer &renderer, const ScreenLayout &base, DisplayState &display)
{
    display.mainOnBottom = mainOnBottom_; // first: a slide across the hinge depends on it
    const bool newList = !geometry_.finished(); // (once a frame: render may run again without a process pass)
    if (newList)
    {
        frame3D_ = renderer_3d::Frame3D{};
        display.threeD.picture = threeDEngine_;
        display.threeD.viewport = -1;
        for (SceneTree &t : trees_)
            if (t.root() && t.geometry() == &geometry_) // the 3D engine's tree: its 3D nodes, after any raw commands
            {
                if (t.nodes3D() > 0 || t.subViewports() > 0 || !geometry_.empty())
                    frame3D_ = build3D(*t.root(), display.threeD);
                else // what build3D gives a scene without a camera
                {
                    display.threeD.control = gx_control::DEFAULT;
                    display.threeD.clearColor = 0;
                    viewportFrame_ = false;
                }
            }
        if (rawThreeDUsed_) // the scene's raw registers instead of its environment's (docs/learning/3d.html 5i)
        {
            const ThreeDState &raw = rawThreeD_.registers;
            const GeometryList *list = display.threeD.geometry;
            const uint8_t priority = display.threeD.priority;
            display.threeD = raw;
            display.threeD.geometry = list;
            const int8_t viewport = display.threeD.viewport;
            display.threeD.priority = priority;
            display.threeD.picture = threeDEngine_;
            display.threeD.viewport = viewport;
        }
    }
    // Sprites may become quads, written after the meshes (docs/learning/3d.html 5g); not with dual-screen 3D
    // or SubViewports, whose main-engine pictures may come every other frame (the sprites would blink).
    renderer.setGeometry(screen_plan::vram().capture.mainBank >= 0 ? nullptr : &geometry_);
    // Toon / Highlight meshes have the toon table: overbright quads can't brighten (docs/learning/3d.html 5h).
    renderer.setToonTableTaken(frame3D_.table != renderer_3d::ShadeTable::None);
    renderer.beginFrame();
    Screens drawn = Screens::None;
    for (const SceneTree &t : trees_)
        if (const Node *root = t.root())
        {
            // Drawn where a slide (the scene's own, the stage's) has moved it.
            ScreenLayout layout = t.layoutFor(base);
            const TransitionPlayer &stageTransition = transition_;
            for (int e = 0; e < ENGINE_COUNT; e++)
                for (const TransitionPlayer *player : {&t.transition(), &stageTransition})
                {
                    int dx, dy;
                    player->slideShift(Engine(e), mainOnBottom_, dx, dy);
                    layout.shiftX[e] += dx;
                    layout.shiftY[e] += dy;
                }
            renderer.build(*root, layout, display, t.drawnScreens());
            drawn = drawn | t.drawnScreens();
        }
    for (int e = 0; e < ENGINE_COUNT; e++)
        if (!includes(drawn, Engine(e)))
            renderer.clear(Engine(e), base, display); // no scene draws with it
    for (SceneTree &t : trees_)
        t.applyTransition(display, t.layoutFor(base)); // over the scenes' own effects
    transition_.apply(display, base);                 // a move's or swap's, over both
    renderer.composeLines(display);                   // last: windows and per-line registers
    if (newList)
    {
        renderer.emitQuads(geometry_); // in front of every mesh; translucent ones blended in 2D order
        GxSwap swap;
        swap.manualSort = renderer.quads().count() > 0 || frame3D_.translucent; // keep the order given
        swap.wBuffer = frame3D_.wBuffer;
        if (rawThreeDUsed_)
        {
            swap.manualSort = swap.manualSort || rawThreeD_.swap.manualSort;
            swap.wBuffer = rawThreeD_.swap.wBuffer;
        }
        geometry_.finish(swap);
    }
    if (half_ != ScreenHalf::Whole)
        geometry_.drawHalf(half_);
    display.threeD.half = half_;
    display.threeD.geometry = &geometry_; // drawn if the main engine's plan has a 3D layer
}

void SceneStage::applyChanges()
{
    // Scene changes: no node code is running. The old scene's screen effects go with it
    // (the new one's ready() may set its own): the engine it drew with, or both if a Dual
    // scene comes or goes.
    // Both screens changing (changeScenes): the sub engine's leaving scene goes first. The main engine's
    // arriving scene decides the VRAM recipe and keeps the other screen's plan, which must not be that of
    // a scene leaving in the same frame (a 3DDual bottom plan under a one-screen recipe: a panic).
    // A Dual scene is always the main engine's, so this leaves dualTree() as it was.
    SceneTree &sub = tree(Engine::Sub);
    if (tree(Engine::Main).pendingScene() && sub.pendingScene())
        sub.unload();
    for (SceneTree &t : trees_)
        if (const SceneData *incoming = t.pendingScene())
        {
            if (isDual(*incoming) || dualTree())
                screen::reset();
            else
                screen::reset(t.engine());
            makeRoomFor(t, *incoming);
            if (t.engine() == Engine::Main)
                rawThreeD_ = RawThreeDRegisters{}; // the new scene starts from the hardware defaults
            t.applySceneChange();
            if (isDual(*incoming))
                mainOnBottom_ = false; // a Dual scene arrives the right way up
        }
    // Screen plan changes (SceneTree::setScreenPlan), covered by their trees' transitions.
    for (SceneTree &t : trees_)
        t.applyPlanChange();
    applyRecipeChange(); // SceneStage::setVramRecipe, covered by the stage's transition

    // Then a move or a swap.
    if (!pendingSwap_.requested)
        return;
    if (pendingSwap_.unloads)
    {
        SceneTree &displaced = tree(*pendingSwap_.unloads);
        displaced.cancelRequest();
        displaced.unload();
        screen::reset(*pendingSwap_.unloads);
    }
    mainOnBottom_ = !mainOnBottom_;
    transition_.beginIn(pendingTransition_); // open (or nothing, after a cut)
    pendingTransition_ = {};
    pendingSwap_ = EngineSwap{};
}
