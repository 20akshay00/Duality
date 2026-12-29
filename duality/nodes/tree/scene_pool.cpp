#include "duality/nodes/tree/scene_pool.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace {
// Slots start at multiples of the strictest alignment, as scene memory itself does.
constexpr size_t ALIGN = alignof(std::max_align_t);
// A growing pool takes about this much at a time: few batches to search for small instances,
// and never more than one unused slot's worth for large ones.
constexpr size_t GROWTH_BYTES = 1024;
} // namespace

void ScenePoolBase::init(Node &owner, const SceneData &scene, const TypeInfo &rootType)
{
    DL_ASSERT(!tree_, "ScenePool '%s': init called twice, or after a spawn", scene.name);
    SceneTree *tree = owner.tree();
    DL_ASSERT(tree, "ScenePool '%s': init needs its owner '%s' inside the scene tree (call it from ready())",
              scene.name, owner.name());
    for (const ScenePoolBase *p = tree->pools_; p; p = p->next_)
        DL_ASSERT(!p->contains(&owner), "ScenePool '%s': owner '%s' is itself a pool instance ('%s'); "
                  "pools inside instances aren't supported yet", scene.name, owner.name(), p->scene_->name);
    setUp(tree, &scene, rootType);
}

const SceneData &ScenePoolBase::chosenScene() const
{
    DL_ASSERT(scene_, "ScenePool: no scene to spawn: choose one in the Inspector, or name it in init()");
    return *scene_;
}

void ScenePoolBase::setUp(SceneTree *tree, const SceneData *chosen, const TypeInfo &rootType)
{
    const SceneData &scene = *chosen;
    SceneInfo info = checkScene(scene); // panics on bad data, naming the scene; once, not per spawn
    DL_ASSERT(info.rootType->inherits(rootType), "ScenePool<%s>: scene '%s' has a %s at its root, not a %s",
              rootType.name, scene.name, info.rootType->name, rootType.name);

    slotBytes_ = (info.memory + ALIGN - 1) / ALIGN * ALIGN;
    scene_ = &scene;
    info_ = info;
    tree_ = tree;
    grows_ = true;
    next_ = tree->pools_;
    tree->pools_ = this;
}

void ScenePoolBase::init(Node &owner, const SceneData &scene, int capacity, const TypeInfo &rootType)
{
    DL_ASSERT(capacity > 0, "ScenePool '%s': capacity must be positive, got %d", scene.name, capacity);
    init(owner, scene, rootType);
    grows_ = false;
    addSlots(capacity);
}

ScenePoolBase::~ScenePoolBase()
{
    if (!tree_)
        return;
    for (SlotBatch *b = batches_; b; b = b->next)
        for (int i = 0; i < b->count; i++)
            if (b->slots[i].loaded.root)
            {
                b->slots[i].loaded.root->removeFromParent(); // leaves the tree, if still in it
                destroy(b->slots[i]);
            }
    for (ScenePoolBase **p = &tree_->pools_; *p; p = &(*p)->next_)
        if (*p == this)
        {
            *p = next_;
            break;
        }
    // Slot memory belongs to scene memory: freed with the scene, nothing to do.
}

// --- Slots --------------------------------------------------------------------------------

size_t ScenePoolBase::batchBytes(size_t slotBytes, int count)
{
    return (slotBytes + sizeof(Slot)) * size_t(count) + sizeof(SlotBatch);
}

void ScenePoolBase::addSlots(int count)
{
    // Each part's size is a multiple of the next one's alignment, so they follow without gaps.
    static_assert(alignof(Slot) <= ALIGN && alignof(SlotBatch) <= alignof(Slot));
    uint8_t *block = static_cast<uint8_t *>(tree_->sceneMemory_->alloc(batchBytes(slotBytes_, count), ALIGN));
    Slot *slots = reinterpret_cast<Slot *>(block + slotBytes_ * size_t(count));
    for (int i = 0; i < count; i++)
        new (&slots[i]) Slot(scene_->name, block + size_t(i) * slotBytes_, slotBytes_);

    SlotBatch **last = &batches_;
    while (*last)
        last = &(*last)->next;
    *last = new (slots + count) SlotBatch{block, slots, count, nullptr};
    capacity_ += count;
}

int ScenePoolBase::slotsToGrowBy() const
{
    if (!grows_)
        return 0;
    size_t available = tree_->sceneMemory_->available();
    available -= std::min(available, ALIGN - 1); // what aligning the batch may take
    if (batchBytes(slotBytes_, 1) > available)
        return 0;
    const size_t room = (available - sizeof(SlotBatch)) / (slotBytes_ + sizeof(Slot));
    const size_t wanted = std::max(GROWTH_BYTES / slotBytes_, size_t(1));
    return int(std::min(room, wanted));
}

bool ScenePoolBase::full() const { return tree_ && active_ == capacity_ && slotsToGrowBy() == 0; }

void ScenePoolBase::panicFull() const
{
    if (!grows_)
        DL_PANIC("ScenePool '%s' is full: %d of %d instances in use (raise its capacity, or "
                 "queueFree instances sooner)", scene_->name, active_, capacity_);

    // Any pool may have taken the memory, so name them all with their live instances.
    char pools[160] = "";
    size_t length = 0;
    for (const ScenePoolBase *p = tree_->pools_; p && length < sizeof pools; p = p->next_)
        length += size_t(std::snprintf(pools + length, sizeof pools - length, "%s%s %d", length ? ", " : "",
                                       p->scene_->name, p->active_));
    DL_PANIC("ScenePool '%s': no scene memory for another instance (%u B, %u B free). Live instances: %s. "
             "queueFree instances sooner, or raise Project Settings > Engine limits > Scene memory",
             scene_->name, unsigned(batchBytes(slotBytes_, 1)), unsigned(tree_->sceneMemory_->available()), pools);
}

ScenePoolBase::Slot *ScenePoolBase::slotAt(const void *address) const
{
    // As integers: comparing pointers into different objects with < isn't defined.
    const uintptr_t a = reinterpret_cast<uintptr_t>(address);
    for (const SlotBatch *b = batches_; b; b = b->next)
    {
        const uintptr_t start = reinterpret_cast<uintptr_t>(b->block);
        if (a >= start && a < start + slotBytes_ * size_t(b->count))
            return &b->slots[(a - start) / slotBytes_];
    }
    return nullptr;
}

// --- Spawning and freeing -----------------------------------------------------------------

Node *ScenePoolBase::spawnNode(Node &parent, const TypeInfo &rootType)
{
    if (!tree_)
    {
        const SceneData &scene = chosenScene();
        SceneTree *tree = parent.tree();
        DL_ASSERT(tree, "ScenePool '%s': the first spawn needs its parent '%s' inside the scene tree", scene.name,
                  parent.name());
        // The pool is a member of the node that owns it, so its own address says whose memory it is in.
        for (const ScenePoolBase *p = tree->pools_; p; p = p->next_)
            DL_ASSERT(!p->contains(this), "ScenePool '%s' belongs to a pool instance ('%s'); "
                      "pools inside instances aren't supported yet", scene.name, p->scene_->name);
        setUp(tree, &scene, rootType);
    }
    if (active_ == capacity_)
    {
        const int more = slotsToGrowBy();
        if (more == 0)
            panicFull();
        addSlots(more);
    }
    Slot *slot = nullptr;
    for (SlotBatch *b = batches_; b && !slot; b = b->next)
        for (int i = 0; i < b->count && !slot; i++)
            if (!b->slots[i].loaded.root)
                slot = &b->slots[i];

    slot->memory.reset();
    slot->loaded = loadScene(*scene_, slot->memory, &info_);
    active_++;
    Node *root = slot->loaded.root;
    parent.addChild(*root); // enters the tree if parent is in it: ready() runs
    return root;
}

bool ScenePoolBase::isInstanceRoot(const Node &node) const
{
    // Compares addresses only: `node` may be any node, even one already destroyed.
    const Slot *slot = slotAt(&node);
    return slot && slot->loaded.root == &node;
}

void ScenePoolBase::release(Node &instanceRoot) { destroy(*slotAt(&instanceRoot)); }

void ScenePoolBase::destroy(Slot &slot)
{
    destroyScene(slot.loaded); // destructors, last node first
    slot.loaded = LoadedScene{};
    active_--;
}
