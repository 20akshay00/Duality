#include "duality/nodes/tree/scene_tree.h"
#include "duality/core/input/input.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/render/textures/screen_plan_change.h"

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/on_screen/screen_place.h"
#include "duality/nodes/2d/on_screen/visible_on_screen_notifier2d.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/3d/sub_viewport.h"
#include "duality/nodes/gui/screen_anchor2d.h"

#include "duality/audio/audio.h"
#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/translation/string_table.h"

// A tree on its own (PC only: tests and the editor), so its blocks come from the heap.
struct SceneTree::OwnMemory
{
    OwnMemory(size_t sceneBytes, size_t frameBytes)
        : sceneBlock(new std::max_align_t[blocks(sceneBytes)]), frameBlock(new std::max_align_t[blocks(frameBytes)]),
          scene("scene", sceneBlock.get(), sceneBytes), frame("frame", frameBlock.get(), frameBytes)
    {
    }
    static size_t blocks(size_t bytes) { return (bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t); }
    std::unique_ptr<std::max_align_t[]> sceneBlock, frameBlock; // aligned for anything placed in them
    BumpAllocator scene, frame;
};

SceneTree::SceneTree() : SceneTree(Engine::Main) {}

SceneTree::SceneTree(Engine engine) : SceneTree(engine, DL_SCENE_MEMORY, DL_FRAME_MEMORY) {}

SceneTree::SceneTree(Engine engine, size_t sceneBytes, size_t frameBytes)
    : engine_(engine), own_(new OwnMemory(sceneBytes, frameBytes)), frameMemory_(&own_->frame),
      sceneMemory_(&own_->scene)
{
}

SceneTree::SceneTree(BumpAllocator &sceneMemory, BumpAllocator &frameMemory, Engine engine, SceneStage &stage)
    : engine_(engine), stage_(&stage), frameMemory_(&frameMemory), sceneMemory_(&sceneMemory)
{
}

GeometryList *SceneTree::geometry()
{
    return stage_ && engine_ == stage_->threeDEngine() && !stage_->drawsSecondHalf() ? &stage_->geometry() : nullptr;
}

ParticlePool *SceneTree::particlePool()
{
    return particlePool_ ? particlePool_ : stage_ ? &stage_->particlePool() : nullptr;
}

RawThreeDRegisters *SceneTree::rawThreeD()
{
    return stage_ && engine_ == stage_->threeDEngine() && !stage_->drawsSecondHalf() ? &stage_->rawThreeD() : nullptr;
}

void SceneTree::setRoot(Node &root)
{
    DL_ASSERT(root.parent() == nullptr, "SceneTree::setRoot: the root can't have a parent");
    unload();
    root_ = &root;
    languageRevision_ = translation::revision(); // its Labels translate as they enter: no change to announce
    root_->propagateTree(root_->receivedFromParent()); // global transforms before ready()
    root_->enterTree(*this); // recursive: children enter (and become ready) first
}

// --- Scenes from data ----------------------------------------------------------------

SceneTree::~SceneTree()
{
    // A code-built root may already be gone (destroyed by its owner), so it is
    // left alone; a loaded scene is ours to destroy.
    if (loaded_.scene)
        unload();
}

void SceneTree::unload()
{
    if (root_)
        root_->exitTree(); // onExitTree, children first: sprites release their textures
    root_ = nullptr;
    freeCount_ = 0; // queued nodes are about to be destroyed anyway
    if (loaded_.scene)
    {
        destroyScene(loaded_); // pool owners' destructors destroy their instances
        loaded_ = LoadedScene{};
        DL_ASSERT(!pools_, "SceneTree::unload: a ScenePool outlived its scene");
        sceneMemory_->reset(); // every node is gone: the whole block is free again
    }
    single_ = false;
    viewLayout_ = ScreenLayout{};
}

int SceneTree::nodesInGroup(uint32_t groupId, Node **out, int capacity) const
{
    int found = 0;
    for (int i = 0; i < GroupMemberships::count(); i++)
    {
        const GroupMembership &pair = GroupMemberships::at(i);
        if (pair.group != groupId || pair.node->tree() != this)
            continue;
        if (found < capacity)
            out[found] = pair.node;
        found++;
    }
    return found;
}

void SceneTree::loadScene(const SceneData &scene)
{
    unload();
    const SceneSettings settings = sceneSettings(scene);
    single_ = settings.layout == SceneLayout::Single; // before entering: pinScreens
    viewLayout_ = ScreenLayout{};
    // Its screens laid out for its plan before its nodes upload anything (render/textures/screen_plan_change.h).
    // The main engine's scene decides the console's VRAM recipe (3D is drawn there).
    // A Single scene keeps the other screen's plan. If no scene is there yet (the start) and that
    // plan doesn't fit the new recipe (the dual-screen one has no Image layers on the sub engine),
    // nothing is on it to keep: every layer Off until its own scene comes. A tree without a stage
    // (the editor's preview) has no other scene either.
    if (engine_ == Engine::Main)
    {
        ScreenPlan other = settings.plan;
        if (single_)
        {
            other = screen_plan::current(Engine::Sub);
            const EngineVram subVram = assignVram(settings.recipe).engines[int(Engine::Sub)];
            if ((!stage_ || !stage_->tree(Engine::Sub).root()) && !layoutVram(other, subVram).ok())
                for (LayerRole &role : other.roles)
                    role = LayerRole::Off;
        }
        screen_plan::change(settings.recipe, settings.plan, other);
    }
    else
        screen_plan::change(engine_, settings.plan);
    loaded_ = ::loadScene(scene, *sceneMemory_); // panics (with names) on bad data or no memory
    root_ = loaded_.root;
    root_->propagateTree(root_->receivedFromParent());
    root_->enterTree(*this);
}

void SceneTree::changeScene(const char *name, const Transition &transition)
{
    const SceneData *scene = scenes::find(name);
    DL_ASSERT(scene, "changeScene: there is no scene '%s'", name);
    changeScene(*scene, transition);
}

void SceneTree::changeScene(const SceneData &scene, const Transition &transition)
{
    if (stage_)
        stage_->changeScene(scene, stage_->screenOf(*this), transition); // it picks the tree
    else
        requestScene(scene, transition);
}

void SceneTree::requestScene(const SceneData &scene, const Transition &transition)
{
    if (transition.kind == Transition::Kind::Cut || transition.outFrames == 0)
    {
        // A cut wins over a running transition. (With inFrames, it opens after the load.)
        transition_.cancel();
        target_ = nullptr;
        pending_ = &scene;
        pendingTransition_ = transition;
        return;
    }
    if (pending_ || !transition_.start(transition))
        return; // during another "out" (or a cut this frame): the first request wins
    target_ = &scene; // from now its input is muted (mutesInput): no node reacts twice
    if (!transition.keepsMusic)
        audio::stopMusic(transition.outFrames); // the new scene may ask for the same song: it turns around
}

void SceneTree::updateTransition()
{
    const bool covered = transition_.step();
    if (covered && target_) // covered: swap at the end of this frame
    {
        pending_ = target_;
        pendingTransition_ = transition_.transition();
        target_ = nullptr;
    }
    if (covered && planTarget_) // covered: the plan changes at the end of this frame
    {
        planPending_ = true;
        planTarget_ = false;
        pendingTransition_ = transition_.transition();
    }
}

void SceneTree::setScreenPlan(const ScreenPlan *plan, const Transition &transition)
{
    if (!plan && !loaded_.scene)
        plan = &standardPlan(); // no scene: the standard plan
    useScenePlan_ = plan == nullptr;
    if (plan)
        requestedPlan_ = *plan;
    if (transition.kind == Transition::Kind::Cut || transition.outFrames == 0)
    {
        planPending_ = true;
        pendingTransition_ = transition;
        return;
    }
    if (!transition_.start(transition))
        return; // during another "out": the first request wins
    planTarget_ = true;
}

bool SceneTree::applyPlanChange()
{
    if (!planPending_)
        return false;
    planPending_ = false;
    const ScreenPlan plan = useScenePlan_ && loaded_.scene ? sceneSettings(*loaded_.scene).plan : requestedPlan_;
    for (Engine e : {Engine::Main, Engine::Sub})
        if (includes(drawnScreens(), e) || (!root_ && e == engine_))
            screen_plan::change(e, plan); // its nodes' VRAM uploaded again (Texture::relayout, ...)
    transition_.beginIn(pendingTransition_);
    pendingTransition_ = {};
    return true;
}

const ScreenPlan &SceneTree::standardPlan()
{
    static const ScreenPlan standard = ScreenPlan::standard();
    return standard;
}

void SceneTree::cancelRequest()
{
    transition_.cancel();
    target_ = pending_ = nullptr;
    planTarget_ = planPending_ = false;
}

bool SceneTree::applySceneChange()
{
    if (!pending_)
        return false;
    const SceneData *scene = pending_;
    pending_ = nullptr;
    loadScene(*scene);
    transition_.beginIn(pendingTransition_); // open (or nothing, after a cut)
    pendingTransition_ = {};
    return true;
}

// --- Screens --------------------------------------------------------------------------

Screens SceneTree::drawnScreens() const
{
    if (!root_)
        return Screens::None;
    return single_ ? screensOf(engine_) : Screens::Both;
}

ScreenLayout SceneTree::layoutFor(const ScreenLayout &base) const
{
    if (!single_)
        return base;
    ScreenLayout l = base;
    const int s = int(engine_);
    l.worldTop[s] = 0;
    l.worldTop[1 - s] = -0x10000; // far above: nothing in the scene's world reaches it
    return l;
}

void SceneTree::pinScreens(Node &node) const
{
    static const uint32_t SCREENS = core::hashName("screens");
    const Property *p = node.type().findProperty(SCREENS);
    if (!p || p->type != PropType::Enum || !p->set)
        return;
    const int32_t value = int32_t(screensOf(engine_)); // enum properties are set as int32
    p->set(node, &value);
}

void SceneTree::countNodeKind(const Node &node, int step)
{
    const TypeInfo &type = node.type();
    if (Node::typeIs<Node3D>(type))
        nodes3D_ += step;
    else if (Node::typeIs<SubViewport>(type))
        subViewports_ += step;
}

// --- Process pass ----------------------------------------------------------------

void SceneTree::process()
{
    if (!root_)
        return;

    // A node's process() may add, remove or move nodes. Walking the links while
    // they change could skip nodes or visit one twice. So: first copy a list of
    // every node (parents before children) into frame memory, then call
    // process() on that list.
    frameMemory_->reset();
    nodeCount_ = countNodes(*root_);
    Node **list = frameMemory_->allocArray<Node *>(nodeCount_);
    size_t next = 0;

    // A language change at the start of this frame (translation::applyLanguageChange): every node
    // hears of it before any node's process(), paused or not (an options menu over the paused game).
    if (languageRevision_ != translation::revision())
    {
        languageRevision_ = translation::revision();
        listNodes(*root_, list, next);
        for (size_t i = 0; i < next; i++)
            if (list[i]->tree_ == this)
            {
                list[i]->engineLanguageChanged();
                if (list[i]->tree_ == this)
                    list[i]->onLanguageChanged();
            }
    }

    // The handlers above may have added nodes: the list has room for those counted at the start, so
    // count again (frame memory was reset for this pass, and the first list is done with).
    if (next > 0)
    {
        frameMemory_->reset();
        nodeCount_ = countNodes(*root_);
        list = frameMemory_->allocArray<Node *>(nodeCount_);
        next = 0;
    }
    listRunning(*root_, ProcessMode::Pausable, pausing::runningModes(), list, next);
    // Asked once: the switch per node cost more than the rest of this loop, and it is needed only while
    // the game is held or slowed.
    const bool heldOver = input::hasHeldOver();
    for (size_t i = 0; i < next; i++)
    {
        // Removed from the tree earlier this frame? Skip it.
        // (Nodes added this frame aren't in the list; they start next frame.)
        if (list[i]->tree_ != this)
            continue;
        std::optional<pausing::InputOf> input;
        if (heldOver)
            input.emplace(list[i]);
        list[i]->engineProcess(); // the engine class's part first (AnimatedSprite2D: next frame)
        if (list[i]->tree_ == this)
            list[i]->process();
    }
}

void SceneTree::notifyLid(bool closed)
{
    callOnEveryNode(closed ? &Node::onLidClosed : &Node::onLidOpened);
}

void SceneTree::notifyPowerButton()
{
    callOnEveryNode(&Node::onPowerButton);
}

void SceneTree::callOnEveryNode(void (Node::*callback)())
{
    if (!root_)
        return;
    // As process(): a list first, since a handler may add or remove nodes.
    frameMemory_->reset();
    nodeCount_ = countNodes(*root_);
    Node **list = frameMemory_->allocArray<Node *>(nodeCount_);
    size_t next = 0;
    listNodes(*root_, list, next);
    for (size_t i = 0; i < nodeCount_; i++)
        if (list[i]->tree_ == this)
            (list[i]->*callback)();
}

size_t SceneTree::countNodes(const Node &node)
{
    size_t count = 1;
    for (Node &child : node.children())
        count += countNodes(child);
    return count;
}

// Pre-order: the node itself, then each child's subtree in order.
void SceneTree::listNodes(Node &node, Node **list, size_t &next)
{
    list[next++] = &node;
    for (Node &child : node.children())
        listNodes(child, list, next);
}

void SceneTree::listRunning(Node &node, ProcessMode inherited, uint32_t running, Node **list, size_t &next)
{
    const ProcessMode mode = node.processMode_ == ProcessMode::Inherit ? inherited : node.processMode_;
    if (running >> int(mode) & 1u)
        list[next++] = &node;
    for (Node &child : node.children())
        listRunning(child, mode, running, list, next);
}

// --- Propagation pass ------------------------------------------------------------

// Each node turns what its parent passes down into what it passes to its own
// children (Node2D: global = parent * local; visible = parent && own).
void SceneTree::propagate()
{
    if (root_)
        root_->propagateTree(root_->receivedFromParent()); // the root's parent is "the world"
    if (!editorMode())
    {
        physics_.carryCharacters(*frameMemory_);
        physics3d_.carryCharacters(*frameMemory_);
    }
}

void SceneTree::propagateFrom(Node &node) { node.propagateTree(node.receivedFromParent()); }

// --- Freeing ---------------------------------------------------------------------

void SceneTree::queueFree(Node &node)
{
    DL_ASSERT(&node != root_, "queueFree: '%s' is the root of the tree (use changeScene)", node.name());
    DL_ASSERT(freeCount_ < DL_FREE_QUEUE, "queueFree: more than %d nodes queued in one frame "
              "(Project Settings > Engine limits > Nodes freed per frame)", DL_FREE_QUEUE);
    freeQueue_[freeCount_++] = &node;
}

// Two phases, so nothing is touched after it has been destroyed:
//   1. Every queued node leaves the tree (onExitTree), unless an ancestor of it
//      is queued too: then it goes with that ancestor and is dropped from the list.
//   2. Each remaining subtree's pool instances are destroyed, innermost first.
// A queued node of the scene itself stays detached in scene memory.
void SceneTree::applyFrees()
{
    int kept = 0;
    for (int i = 0; i < freeCount_; i++)
    {
        Node *node = freeQueue_[i];
        bool ancestorQueued = false;
        for (Node *a = node->parent_; a && !ancestorQueued; a = a->parent_)
            ancestorQueued = a->queuedFree_;
        if (ancestorQueued)
            continue;
        node->removeFromParent();
        freeQueue_[kept++] = node;
    }
    for (int i = 0; i < kept; i++)
        releaseInstances(*freeQueue_[i]);
    freeCount_ = 0;
}

void SceneTree::releaseInstances(Node &node)
{
    // Children first (instances spawned inside an instance go before it). Each
    // child's successor is read before the child can be destroyed and unlinked.
    for (Node *child = node.firstChild_; child;)
    {
        Node *next = child->nextSibling_;
        releaseInstances(*child);
        child = next;
    }
    if (node.weaklyReferenced_)
        node.emptyWeakRefs(); // a node of the scene itself isn't destroyed yet, but is gone for the game
    if (ScenePoolBase *pool = poolOf(node))
        pool->release(node);
}

ScenePoolBase *SceneTree::poolOf(const Node &instanceRoot) const
{
    for (ScenePoolBase *p = pools_; p; p = p->next_)
        if (p->isInstanceRoot(instanceRoot))
            return p;
    return nullptr;
}

// --- Cameras ------------------------------------------------------------------------------

void SceneTree::addCamera(Camera2D &camera)
{
    DL_ASSERT(cameraCount_ < MAX_CAMERAS, "more than %d Camera2Ds in the tree "
              "(Project Settings > Engine limits > Camera2Ds)", MAX_CAMERAS);
    cameras_[cameraCount_++] = &camera;
}

void SceneTree::removeCamera(Camera2D &camera)
{
    for (int i = 0; i < cameraCount_; i++)
        if (cameras_[i] == &camera)
        {
            for (int j = i; j + 1 < cameraCount_; j++)
                cameras_[j] = cameras_[j + 1];
            cameraCount_--;
            return;
        }
}

void SceneTree::updateCameras(const ScreenLayout &layout)
{
    viewLayout_ = layout;
    for (int i = 0; i < cameraCount_; i++)
        if (cameras_[i]->enabled)
            cameras_[i]->updateView(layout);
    // Anchors after the cameras (a 2D target's place on the screen depends on the view), then
    // their subtrees' transforms again, as they moved after propagate().
    for (ScreenAnchor2D *a = anchors_; a; a = a->nextAnchor)
        if (a->follow(*this, layout))
            a->propagateTree(a->receivedFromParent());
}

void SceneTree::addAnchor(ScreenAnchor2D &anchor)
{
    // At the end: in the order they entered, so an anchor inside another moves after it.
    ScreenAnchor2D **end = &anchors_;
    while (*end)
        end = &(*end)->nextAnchor;
    anchor.nextAnchor = nullptr;
    *end = &anchor;
}

void SceneTree::removeAnchor(ScreenAnchor2D &anchor)
{
    for (ScreenAnchor2D **a = &anchors_; *a; a = &(*a)->nextAnchor)
        if (*a == &anchor)
        {
            *a = anchor.nextAnchor;
            anchor.nextAnchor = nullptr;
            return;
        }
}

void SceneTree::updateScreenNotifiers()
{
    if (!notifiers_)
        return;
    // The world point at each screen's top left, once for all: through its camera, and for what is under
    // a CanvasLayer.
    Vector2 origins[2][ENGINE_COUNT];
    for (int e = 0; e < ENGINE_COUNT; e++)
        for (bool canvasLayer : {false, true})
            origins[canvasLayer][e] = screenOrigin(*this, Engine(e), viewLayout_, canvasLayer);
    const Screens drawn = drawnScreens();

    for (VisibleOnScreenNotifier2D *n = notifiers_; n; n = nextToCheck_)
    {
        nextToCheck_ = n->nextNotifier_; // removeScreenNotifier() moves it on if a handler removes that one
        if (!pausing::runs(*n))
            continue; // hears nothing now, and is compared again once it runs
        const Vector2 half = n->size / 2, at = n->globalPosition();
        bool inView = false;
        for (int e = 0; e < ENGINE_COUNT && !inView; e++)
        {
            if (!includes(drawn, Engine(e)))
                continue;
            const Vector2 p = at - origins[n->underCanvasLayer_][e];
            inView = p.x + half.x > 0 && p.x - half.x < viewLayout_.width && p.y + half.y > 0 &&
                     p.y - half.y < viewLayout_.height;
        }
        if (inView == n->onScreen_)
            continue;
        n->onScreen_ = inView;
        const pausing::InputOf input(n);
        (inView ? n->screenEntered : n->screenExited).emit();
    }
    nextToCheck_ = nullptr;
}

void SceneTree::addScreenNotifier(VisibleOnScreenNotifier2D &notifier)
{
    // At the front: one added by a handler is checked from the next frame.
    notifier.nextNotifier_ = notifiers_;
    notifiers_ = &notifier;
}

void SceneTree::removeScreenNotifier(VisibleOnScreenNotifier2D &notifier)
{
    if (nextToCheck_ == &notifier)
        nextToCheck_ = notifier.nextNotifier_;
    for (VisibleOnScreenNotifier2D **n = &notifiers_; *n; n = &(*n)->nextNotifier_)
        if (*n == &notifier)
        {
            *n = notifier.nextNotifier_;
            notifier.nextNotifier_ = nullptr;
            return;
        }
}

const Camera2D *SceneTree::cameraFor(Engine screen) const
{
    for (int i = cameraCount_ - 1; i >= 0; i--)
        if (cameras_[i]->covers(screen))
            return cameras_[i];
    return nullptr;
}
