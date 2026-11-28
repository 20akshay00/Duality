#include "duality/nodes/tree/scene_pool.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstddef>
#include <cstdint>

void ScenePoolBase::init(Node &owner, const SceneData &scene, int capacity, const TypeInfo &rootType)
{
    DL_ASSERT(!scene_, "ScenePool '%s': init called twice", scene.name);
    DL_ASSERT(capacity > 0, "ScenePool '%s': capacity must be positive, got %d", scene.name, capacity);
    SceneTree *tree = owner.tree();
    DL_ASSERT(tree, "ScenePool '%s': init needs its owner '%s' inside the scene tree (call it from ready())",
              scene.name, owner.name());
    for (const ScenePoolBase *p = tree->pools_; p; p = p->next_)
        DL_ASSERT(!p->contains(&owner), "ScenePool '%s': owner '%s' is itself a pool instance ('%s'); "
                  "pools inside instances aren't supported yet", scene.name, owner.name(), p->scene_->name);

    SceneInfo info = checkScene(scene); // panics on bad data, naming the scene; once, not per spawn
    DL_ASSERT(info.rootType->inherits(rootType), "ScenePool<%s>: scene '%s' has a %s at its root, not a %s",
              rootType.name, scene.name, info.rootType->name, rootType.name);

    // Slots start at multiples of the strictest alignment, as scene memory itself does.
    constexpr size_t ALIGN = alignof(std::max_align_t);
    slotBytes_ = (info.memory + ALIGN - 1) / ALIGN * ALIGN;
    BumpAllocator &memory = *tree->sceneMemory_;
    block_ = static_cast<uint8_t *>(memory.alloc(slotBytes_ * size_t(capacity), ALIGN));
    slots_ = static_cast<Slot *>(memory.alloc(sizeof(Slot) * size_t(capacity), alignof(Slot)));
    for (int i = 0; i < capacity; i++)
        new (&slots_[i]) Slot(scene.name, block_ + size_t(i) * slotBytes_, slotBytes_);

    scene_ = &scene;
    info_ = info;
    tree_ = tree;
    capacity_ = capacity;
    next_ = tree->pools_;
    tree->pools_ = this;
}

ScenePoolBase::~ScenePoolBase()
{
    if (!scene_)
        return;
    for (int i = 0; i < capacity_; i++)
        if (slots_[i].loaded.root)
        {
            slots_[i].loaded.root->removeFromParent(); // leaves the tree, if still in it
            destroy(slots_[i]);
        }
    for (ScenePoolBase **p = &tree_->pools_; *p; p = &(*p)->next_)
        if (*p == this)
        {
            *p = next_;
            break;
        }
    // Slot memory belongs to scene memory: freed with the scene, nothing to do.
}

Node *ScenePoolBase::spawnNode(Node &parent)
{
    DL_ASSERT(scene_, "ScenePool: spawn before init");
    Slot *slot = nullptr;
    for (int i = 0; i < capacity_ && !slot; i++)
        if (!slots_[i].loaded.root)
            slot = &slots_[i];
    DL_ASSERT(slot, "ScenePool '%s' is full: %d of %d instances in use (raise its capacity, or "
              "queueFree instances sooner)", scene_->name, active_, capacity_);

    slot->memory.reset();
    slot->loaded = loadScene(*scene_, slot->memory, &info_);
    active_++;
    parent.addChild(*slot->loaded.root); // enters the tree if parent is in it: ready() runs
    return slot->loaded.root;
}

bool ScenePoolBase::isInstanceRoot(const Node &node) const
{
    // Compares addresses only: `node` may be any node, even one already destroyed.
    if (!contains(&node))
        return false;
    size_t index = size_t(reinterpret_cast<const uint8_t *>(&node) - block_) / slotBytes_;
    return slots_[index].loaded.root == &node;
}

void ScenePoolBase::release(Node &instanceRoot)
{
    size_t index = size_t(reinterpret_cast<uint8_t *>(&instanceRoot) - block_) / slotBytes_;
    destroy(slots_[index]);
}

void ScenePoolBase::destroy(Slot &slot)
{
    destroyScene(slot.loaded); // destructors, last node first
    slot.loaded = LoadedScene{};
    active_--;
}

bool ScenePoolBase::contains(const void *address) const
{
    // As integers: comparing pointers into different objects with < isn't defined.
    uintptr_t a = reinterpret_cast<uintptr_t>(address), start = reinterpret_cast<uintptr_t>(block_);
    return a >= start && a < start + slotBytes_ * size_t(capacity_);
}
