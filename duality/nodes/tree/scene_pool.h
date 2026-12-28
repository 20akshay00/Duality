// ScenePool: instances of a scene, created while the game runs (Godot's
// PackedScene.instantiate()), in slots that are used again: no heap.
//
//     class Catcher : public Node2D {
//         const SceneData *fruitScene = nullptr; // a Scene property: "fruitScene": "fruit"
//         ScenePool<Fruit> pool;                 // the scene's root must be a Fruit
//         void ready() override { pool.init(*this, *fruitScene); }
//         void process() override { Fruit *f = pool.spawn(*this); ... }
//     };
//     // later, in Fruit:  queueFree();   (the slot is free at the end of the frame)
//
//   init(owner, scene)
//       Checks the scene once (the loader's pass 1: checkScene). The pool takes
//       slots from the owner's tree's scene memory as spawns need them, about
//       1 KB at a time, and keeps them until the scene unloads.
//   init(owner, scene, capacity)
//       Takes exactly `capacity` slots now and never more: a spawn within them
//       always has its memory, and one past them panics.
//   spawn(parent)
//       Loads the scene into a free slot with the normal loader, adds the
//       instance to `parent` (it enters the tree: onEnterTree, ready()).
//       Panics if full() (every slot is in use and the pool can't take another),
//       naming the scene and what fills the memory.
//   queueFree() on an instance's root
//       At the end of the frame the instance leaves the tree, its destructors
//       run (last node first) and the slot is free again.
//
// When the pool itself is destroyed (its owner is, at a scene change), live
// instances are destroyed first. Pools belong to nodes of the scene itself:
// a pool inside a pool instance is not supported (yet) and panics.
//
// Walkthrough: docs/learning/spawning-signals-collision.html, section 2.

#pragma once

#include "duality/core/memory/bump_allocator.h"
#include "duality/nodes/io/scene_loader.h"

class SceneTree;

class ScenePoolBase
{
public:
    ScenePoolBase() = default;
    ~ScenePoolBase();
    ScenePoolBase(const ScenePoolBase &) = delete;
    ScenePoolBase &operator=(const ScenePoolBase &) = delete;

    const SceneData *scene() const { return scene_; }
    int capacity() const { return capacity_; }     // slots taken so far: a growing pool starts at 0
    int active() const { return active_; }          // live instances
    bool grows() const { return grows_; }           // made without a capacity
    bool full() const;                              // spawn() would panic
    size_t slotBytes() const { return slotBytes_; } // memory per instance
    const ScenePoolBase *nextPool() const { return next_; } // SceneTree::firstPool()'s list

protected:
    void init(Node &owner, const SceneData &scene, const TypeInfo &rootType); // grows
    void init(Node &owner, const SceneData &scene, int capacity, const TypeInfo &rootType);
    Node *spawnNode(Node &parent);

private:
    friend class SceneTree; // finds instance roots and releases them (applyFrees)

    struct Slot
    {
        BumpAllocator memory;
        LoadedScene loaded; // loaded.root == nullptr: the slot is free
        Slot(const char *name, void *block, size_t bytes) : memory(name, block, bytes) {}
    };

    // Slots taken together, in one piece of scene memory: the instances' blocks, the Slots, this.
    struct SlotBatch
    {
        uint8_t *block;
        Slot *slots;
        int count;
        SlotBatch *next;
    };

    static size_t batchBytes(size_t slotBytes, int count);
    void addSlots(int count);
    int slotsToGrowBy() const; // 0: a fixed pool, or scene memory has no room for one more
    [[noreturn]] void panicFull() const;

    Slot *slotAt(const void *address) const; // the slot whose block holds it, or nullptr
    bool isInstanceRoot(const Node &node) const;
    void release(Node &instanceRoot); // already out of the tree
    void destroy(Slot &slot);
    bool contains(const void *address) const { return slotAt(address) != nullptr; }

    const SceneData *scene_ = nullptr;
    SceneInfo info_;                // checkScene's result, so spawns skip the check
    SceneTree *tree_ = nullptr;
    SlotBatch *batches_ = nullptr;  // oldest first
    size_t slotBytes_ = 0;
    int capacity_ = 0;
    int active_ = 0;
    bool grows_ = false;
    ScenePoolBase *next_ = nullptr; // SceneTree's list of pools
};

// The typed front: spawn() returns the scene's root as a T*, checked once in init().
template <class T>
class ScenePool : public ScenePoolBase
{
public:
    void init(Node &owner, const SceneData &scene) { ScenePoolBase::init(owner, scene, T::TYPE); }
    void init(Node &owner, const SceneData &scene, int capacity)
    {
        ScenePoolBase::init(owner, scene, capacity, T::TYPE);
    }
    T *spawn(Node &parent) { return static_cast<T *>(spawnNode(parent)); }
};
