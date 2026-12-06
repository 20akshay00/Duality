// ScenePool: instances of a scene, created while the game runs (Godot's
// PackedScene.instantiate()), in fixed slots: no heap.
//
//     class Catcher : public Node2D {
//         const SceneData *fruitScene = nullptr; // a Scene property: "fruitScene": "fruit"
//         ScenePool<Fruit> pool;                 // the scene's root must be a Fruit
//         void ready() override { pool.init(*this, *fruitScene, 12); }
//         void process() override { Fruit *f = pool.spawn(*this); ... }
//     };
//     // later, in Fruit:  queueFree();   (the slot is free at the end of the frame)
//
//   init(owner, scene, capacity)
//       Checks the scene once (the loader's pass 1: checkScene) and takes
//       capacity x (what one instance needs) from the owner's tree's scene
//       memory: part of the scene's budget, released with the scene.
//   spawn(parent)
//       Loads the scene into a free slot with the normal loader, adds the
//       instance to `parent` (it enters the tree: onEnterTree, ready()).
//       A full pool panics, naming the scene and the capacity.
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
    int capacity() const { return capacity_; }
    int active() const { return active_; }          // live instances
    size_t slotBytes() const { return slotBytes_; } // memory per instance
    const ScenePoolBase *nextPool() const { return next_; } // SceneTree::firstPool()'s list

protected:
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

    bool isInstanceRoot(const Node &node) const;
    void release(Node &instanceRoot); // already out of the tree
    void destroy(Slot &slot);
    bool contains(const void *address) const; // inside this pool's slot memory?

    const SceneData *scene_ = nullptr;
    SceneInfo info_;                // checkScene's result, so spawns skip the check
    SceneTree *tree_ = nullptr;
    Slot *slots_ = nullptr;
    uint8_t *block_ = nullptr;
    size_t slotBytes_ = 0;
    int capacity_ = 0;
    int active_ = 0;
    ScenePoolBase *next_ = nullptr; // SceneTree's list of pools
};

// The typed front: spawn() returns the scene's root as a T*, checked once in init().
template <class T>
class ScenePool : public ScenePoolBase
{
public:
    void init(Node &owner, const SceneData &scene, int capacity)
    {
        ScenePoolBase::init(owner, scene, capacity, T::TYPE);
    }
    T *spawn(Node &parent) { return static_cast<T *>(spawnNode(parent)); }
};
