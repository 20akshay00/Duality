#include "duality/scene/scene_tree.h"

#include "duality/core/assert.h"

void SceneTree::setRoot(Node &root)
{
    DL_ASSERT(root.parent() == nullptr, "SceneTree::setRoot: the root can't have a parent");
    unload();
    root_ = &root;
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
    if (loaded_.scene)
    {
        destroyScene(loaded_);
        loaded_ = LoadedScene{};
        sceneMemory_.reset(); // every node is gone: the whole block is free again
    }
}

void SceneTree::loadScene(const SceneData &scene)
{
    unload();
    loaded_ = ::loadScene(scene, sceneMemory_); // panics (with names) on bad data or no memory
    root_ = loaded_.root;
    root_->enterTree(*this);
}

void SceneTree::changeScene(const char *name)
{
    const SceneData *scene = scenes::find(name);
    DL_ASSERT(scene, "changeScene: there is no scene '%s'", name);
    pending_ = scene;
}

void SceneTree::changeScene(const SceneData &scene) { pending_ = &scene; }

void SceneTree::applySceneChange()
{
    if (!pending_)
        return;
    const SceneData *scene = pending_;
    pending_ = nullptr;
    loadScene(*scene);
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
    frameMemory_.reset();
    nodeCount_ = countNodes(*root_);
    Node **list = frameMemory_.allocArray<Node *>(nodeCount_);
    size_t next = 0;
    listNodes(*root_, list, next);

    for (size_t i = 0; i < nodeCount_; i++)
    {
        // Removed from the tree earlier this frame? Skip it.
        // (Nodes added this frame aren't in the list; they start next frame.)
        if (list[i]->tree_ == this)
            list[i]->process();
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

void SceneTree::propagate()
{
    if (!root_)
        return;
    static const Transform2D identity; // the root's parent is "the world": no transform
    propagateFrom(*root_, {&identity, true});
}

// Each node turns what its parent passes down into what it passes to its own
// children (Node2D: global = parent * local; visible = parent && own).
void SceneTree::propagateFrom(Node &node, InheritedState fromParent)
{
    InheritedState mine = node.propagate(fromParent);
    for (Node &child : node.children())
        propagateFrom(child, mine);
}
