// ScenePool: instances of a scene, created while the game runs (Godot's
// PackedScene.instantiate()), in slots that are used again: no heap.
//
//     class Catcher : public Node2D {
//         ScenePool<Fruit> fruit;  // a Scene property: "fruit": "fruit"; the scene's root must be a Fruit
//         void process() override { Fruit *f = fruit.spawn(*this); ... }
//     };
//     // later, in Fruit:  queueFree();   (the slot is free at the end of the frame)
//
//   The pool sets itself up at its first spawn: it checks the scene once (the
//   loader's pass 1: checkScene), then takes slots from the tree's scene memory
//   as spawns need them, about 1 KB at a time, and keeps them until the scene
//   unloads. ready() can do it earlier, or differently:
//
//   init(owner)
//       Sets up now, so a wrong scene is reported as the level loads.
//   init(owner, capacity)
//       Takes exactly `capacity` slots now and never more: a spawn within them
//       always has its memory, and one past them panics.
//   init(owner, scene), init(owner, scene, capacity)
//       The same for a scene the code chooses.
//
//   With a scene per screen, a pool that spawns into the other screen's scene
//   needs init(*this) in ready(): a first spawn takes the memory of the parent's
//   scene, which may go before the pool does.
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

    // The registry's hook (ValueStandIn): the pool is a Scene property. Once it is set up its slots
    // are the size of its scene's instances, so a later change (the live Inspector's) does nothing.
    using PropertyValue = const SceneData *;
    const SceneData *propertyValue() const { return scene_; }
    void setPropertyValue(const SceneData *scene)
    {
        if (!tree_)
            scene_ = scene;
    }

    const SceneData *scene() const { return scene_; }
    int capacity() const { return capacity_; }     // slots taken so far: a growing pool starts at 0
    int active() const { return active_; }          // live instances
    bool grows() const { return grows_; }           // made without a capacity
    bool full() const;                              // spawn() would panic (false until the pool is set up)
    size_t slotBytes() const { return slotBytes_; } // memory per instance
    const ScenePoolBase *nextPool() const { return next_; } // SceneTree::firstPool()'s list

protected:
    const SceneData &chosenScene() const; // the property's; panics if none is chosen
    void init(Node &owner, const SceneData &scene, const TypeInfo &rootType); // grows
    void init(Node &owner, const SceneData &scene, int capacity, const TypeInfo &rootType);
    Node *spawnNode(Node &parent, const TypeInfo &rootType);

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

    void setUp(SceneTree *tree, const SceneData *scene, const TypeInfo &rootType); // checks, grows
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
    SceneTree *tree_ = nullptr;     // nullptr: not set up yet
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
    void init(Node &owner) { init(owner, chosenScene()); }
    void init(Node &owner, int capacity) { init(owner, chosenScene(), capacity); }
    void init(Node &owner, const SceneData &scene) { ScenePoolBase::init(owner, scene, T::TYPE); }
    void init(Node &owner, const SceneData &scene, int capacity)
    {
        ScenePoolBase::init(owner, scene, capacity, T::TYPE);
    }
    T *spawn(Node &parent) { return static_cast<T *>(spawnNode(parent, T::TYPE)); }
};
