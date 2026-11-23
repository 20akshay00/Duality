// SceneTree: holds the root node and runs the per-frame passes over the tree.
//
//   process()    calls process() on every node, parents first
//   propagate()  computes every Node2D's global transform and visibility, parents first
//
// The app loop calls both once per frame (duality/app.cpp).
//
// The root is either a node built in code (setRoot) or a scene loaded from
// data (loadScene / changeScene), whose nodes live in the tree's scene memory.
// Loading a scene first unloads the current one: its nodes leave the tree
// (onExitTree: textures are released), are destroyed, and scene memory is
// reset in one step. Walkthrough: docs/scenes.html, sections 4 and 7.

#pragma once

#include "duality/core/memory/bump_allocator.h"
#include "duality/scene/node.h"
#include "duality/scene/scene_loader.h"

#include <cstddef>

// Bytes of scene memory; a game can override it (-DDL_SCENE_MEMORY=...).
// 64 KB holds about 650 Sprite2Ds on the DS.
#ifndef DL_SCENE_MEMORY
#define DL_SCENE_MEMORY (64 * 1024)
#endif

class SceneTree
{
public:
    SceneTree() = default;
    ~SceneTree(); // destroys a loaded scene's nodes (code-built roots belong to their creator)
    SceneTree(const SceneTree &) = delete;
    SceneTree &operator=(const SceneTree &) = delete;

    // Make `root` the root of the tree. It and its whole subtree enter the
    // tree, which calls ready() on nodes that haven't been ready before.
    // A loaded scene that was the root is unloaded first.
    void setRoot(Node &root);
    Node *root() const { return root_; }

    // Unload the current scene (if any) and load `scene` now: its nodes are
    // built in scene memory, enter the tree, and become ready.
    void loadScene(const SceneData &scene);

    // Ask for a scene change at the end of the frame (safe to call from any
    // node's process(), including one that's about to be destroyed). Panics
    // if there's no scene of that name.
    void changeScene(const char *name);
    void changeScene(const SceneData &scene);
    void applySceneChange(); // called by the app loop at the end of each frame

    // Remove the root from the tree; destroy it if it was a loaded scene.
    void unload();

    const SceneData *currentScene() const { return loaded_.scene; } // nullptr: code-built or none

    void process();
    void propagate();

    size_t nodeCount() const { return nodeCount_; } // as of the last process()
    const BumpAllocator &frameMemory() const { return frameMemory_; }
    const BumpAllocator &sceneMemory() const { return sceneMemory_; }

private:
    static size_t countNodes(const Node &node);
    static void listNodes(Node &node, Node **list, size_t &next);
    static void propagateFrom(Node &node, InheritedState fromParent);

    Node *root_ = nullptr;
    size_t nodeCount_ = 0;

    LoadedScene loaded_;                    // the current scene, if loaded from data
    const SceneData *pending_ = nullptr;   // requested by changeScene()

    // Scratch memory, reset at the start of every frame.
    StaticBumpAllocator<16 * 1024> frameMemory_{"frame"};
    // The current scene's nodes, reset on every scene change.
    StaticBumpAllocator<DL_SCENE_MEMORY> sceneMemory_{"scene"};
};
