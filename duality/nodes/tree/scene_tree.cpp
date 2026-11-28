#include "duality/nodes/tree/scene_tree.h"

#include "duality/nodes/2d/camera2d.h"

#include "duality/audio/audio.h"
#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/core/input/input.h"
#include "duality/render/screen_effects.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/scene_stage.h"

SceneTree::SceneTree()
    : ownBlock_(new uint8_t[DL_SCENE_MEMORY + DL_FRAME_MEMORY]),
      ownScene_(new BumpAllocator("scene", ownBlock_.get(), DL_SCENE_MEMORY)),
      ownFrame_(new BumpAllocator("frame", ownBlock_.get() + DL_SCENE_MEMORY, DL_FRAME_MEMORY)),
      frameMemory_(ownFrame_.get()), sceneMemory_(ownScene_.get())
{
}

SceneTree::SceneTree(BumpAllocator &sceneMemory, BumpAllocator &frameMemory)
    : frameMemory_(&frameMemory), sceneMemory_(&sceneMemory)
{
}

void SceneTree::setRoot(Node &root)
{
    DL_ASSERT(root.parent() == nullptr, "SceneTree::setRoot: the root can't have a parent");
    unload();
    root_ = &root;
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
}

void SceneTree::loadScene(const SceneData &scene)
{
    unload();
    loaded_ = ::loadScene(scene, *sceneMemory_); // panics (with names) on bad data or no memory
    single_ = sceneSettings(scene).layout == SceneLayout::Single; // before entering: pinScreens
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
        stage_->changeScene(scene, stage_->screenOf(*this), transition);
    else
        request(scene, transition, false);
}

void SceneTree::request(const SceneData &scene, const Transition &transition, bool evicts)
{
    if (transition.kind == Transition::Kind::Cut || transition.outFrames == 0)
    {
        // A cut wins over a running transition. (With inFrames, it opens after the load.)
        transition_.cancel();
        target_ = nullptr;
        input::setMuted(false);
        pending_ = &scene;
        pendingTransition_ = transition;
        pendingEvicts_ = evicts;
        return;
    }
    if (pending_ || !transition_.start(transition))
        return; // during another "out" (or a cut this frame): the first request wins
    target_ = &scene;
    targetEvicts_ = evicts;
    input::setMuted(true); // from now: no node reacts twice
    if (!transition.keepsMusic)
        audio::stopMusic(transition.outFrames); // the new scene may ask for the same song: it turns around
}

void SceneTree::updateTransition()
{
    if (transition_.step() && target_) // covered: swap at the end of this frame
    {
        pending_ = target_;
        pendingTransition_ = transition_.transition();
        pendingEvicts_ = targetEvicts_;
        target_ = nullptr;
    }
}

void SceneTree::cancelRequest()
{
    if (target_ || pending_)
        input::setMuted(false);
    transition_.cancel();
    target_ = pending_ = nullptr;
    pendingEvicts_ = targetEvicts_ = false;
}

bool SceneTree::applySceneChange()
{
    if (!pending_)
        return false;
    const SceneData *scene = pending_;
    const bool evicts = pendingEvicts_;
    pending_ = nullptr;
    pendingEvicts_ = false;
    // End of the frame: no node code is running. The old scene's screen effects go with
    // it; the new scene's ready() may set its own, so reset first: both screens', unless
    // one Single scene replaces another in a stage.
    if (!stage_ || evicts || !single_ || sceneSettings(*scene).layout == SceneLayout::Dual)
        screen::reset();
    else
        screen::reset(engine_);
    if (evicts && stage_)
        stage_->emptyOtherThan(*this); // first: its scene memory is freed for this one
    loadScene(*scene);
    transition_.beginIn(pendingTransition_); // open (or nothing, after a cut)
    pendingTransition_ = {};
    input::setMuted(false);
    return true;
}

// --- Screens --------------------------------------------------------------------------

uint8_t SceneTree::drawnScreens() const
{
    if (!root_)
        return 0;
    if (!single_)
        return 3;
    return engine_ == Screen::Top ? 1 : 2;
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
    const int32_t value = engine_ == Screen::Top ? 1 : 2; // Screens::Top, Screens::Bottom
    p->set(node, &value);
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
    listNodes(*root_, list, next);

    for (size_t i = 0; i < nodeCount_; i++)
    {
        // Removed from the tree earlier this frame? Skip it.
        // (Nodes added this frame aren't in the list; they start next frame.)
        if (list[i]->tree_ != this)
            continue;
        list[i]->engineProcess(); // the engine class's part first (AnimatedSprite2D: next frame)
        if (list[i]->tree_ == this)
            list[i]->process();
    }
}

void SceneTree::notifyLid(bool closed)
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
        {
            if (closed)
                list[i]->onPaused();
            else
                list[i]->onResumed();
        }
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

// --- Propagation pass ------------------------------------------------------------

// Each node turns what its parent passes down into what it passes to its own
// children (Node2D: global = parent * local; visible = parent && own).
void SceneTree::propagate()
{
    if (root_)
        root_->propagateTree(root_->receivedFromParent()); // the root's parent is "the world"
}

// --- Freeing ---------------------------------------------------------------------

void SceneTree::queueFree(Node &node)
{
    DL_ASSERT(&node != root_, "queueFree: '%s' is the root of the tree (use changeScene)", node.name());
    DL_ASSERT(freeCount_ < DL_FREE_QUEUE, "queueFree: more than %d nodes queued in one frame "
              "(raise DL_FREE_QUEUE)", DL_FREE_QUEUE);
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
    DL_ASSERT(cameraCount_ < MAX_CAMERAS, "more than %d Camera2Ds in the tree", MAX_CAMERAS);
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
    for (int i = 0; i < cameraCount_; i++)
        if (cameras_[i]->enabled)
            cameras_[i]->updateView(layout);
}

const Camera2D *SceneTree::cameraFor(Screen screen) const
{
    for (int i = cameraCount_ - 1; i >= 0; i--)
        if (cameras_[i]->covers(screen))
            return cameras_[i];
    return nullptr;
}
