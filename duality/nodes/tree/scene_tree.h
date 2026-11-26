// SceneTree: holds the root node and runs the per-frame passes over the tree.
//
//   gui().update()  the GUI pass: focus, taps, ui_accept (gui_input.h), before process()
//   process()     calls process() on every node, parents first
//   propagate()   computes every Node2D's global transform and visibility, parents first
//   updateCameras()  each Camera2D's view, from where its target is now (camera2d.h)
//   physics().update()  the overlap pass: areaEntered / areaExited (collision.h)
//   applyFrees()  removes the nodes queueFree()'d this frame; frees ScenePool slots
//
// The app loop calls them once per frame, in this order (duality/app.cpp).
//
// The root is either a node built in code (setRoot) or a scene loaded from
// data (loadScene / changeScene), whose nodes live in the tree's scene memory.
// Loading a scene first unloads the current one: its nodes leave the tree
// (onExitTree: textures are released), are destroyed, and scene memory is
// reset in one step. Walkthrough: docs/scenes.html, sections 4 and 7.

#pragma once

#include "duality/core/memory/bump_allocator.h"
#include "duality/nodes/tree/physics_server.h"
#include "duality/nodes/tree/gui_input.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/io/scene_loader.h"
#include "duality/nodes/tree/transition.h"

#include <cstddef>

// Bytes of scene memory; a game can override it (-DDL_SCENE_MEMORY=...).
// 64 KB holds about 650 Sprite2Ds on the DS.
#ifndef DL_SCENE_MEMORY
#define DL_SCENE_MEMORY (64 * 1024)
#endif

// How many queueFree() calls one frame can hold.
#ifndef DL_FREE_QUEUE
#define DL_FREE_QUEUE 128
#endif

class Camera2D;
class ScenePoolBase;
class Tween;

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

    // Ask for a scene change (safe to call from any node's process(), including
    // one that's about to be destroyed). Panics if there's no scene of that name.
    // Without a transition (a cut) the scene changes at the end of this frame;
    // with one, at the end of the frame its "out" covers the screen (transition.h).
    // A request during another transition's "out" is ignored (the first wins); a
    // cut always wins.
    void changeScene(const char *name, const Transition &transition = {});
    void changeScene(const SceneData &scene, const Transition &transition = {});
    void applySceneChange(); // called by the app loop at the end of each frame

    // onPaused() (lid closed) or onResumed() on every node, parents first; the app
    // loop calls it before the GUI pass on the frame the lid changes.
    void notifyLid(bool closed);
    bool hasPendingSceneChange() const { return pending_ != nullptr; }

    // The running transition: the app loop steps it once per frame after process()
    // and lays its effect over each screen's (renderer output).
    void updateTransition();
    void applyTransition(DisplayState &display, const ScreenLayout &layout) { transition_.apply(display, layout); }
    bool transitioning() const { return transition_.active(); }

    // A tween owned by no node (tween.h): it runs until it finishes or is killed,
    // across scene changes (steps aimed at destroyed nodes are dropped).
    Tween &createTween();
    const TransitionPlayer &transition() const { return transition_; }

    // Remove the root from the tree; destroy it if it was a loaded scene.
    void unload();

    const SceneData *currentScene() const { return loaded_.scene; } // nullptr: code-built or none

    // Editor mode (the editor's preview, docs/editor-plan.md, section 4.5): nodes
    // enter the tree as usual for the engine (textures upload, cameras register),
    // but the game's hooks never run: no onEnterTree(), ready() or onExitTree(), and
    // no sound starts. The editor never calls process(). Set before loading.
    void setEditorMode(bool on) { editorMode_ = on; }
    bool editorMode() const { return editorMode_; }

    void process();
    void propagate();
    void applyFrees(); // end of the frame: see Node::queueFree

    // The overlap pass (collision.h); the app loop runs physics().update()
    // after propagate().
    PhysicsServer &physics() { return physics_; }

    // The GUI pass (gui_input.h); the app loop runs gui().update() before process().
    GuiInput &gui() { return gui_; }
    const GuiInput &gui() const { return gui_; }
    const PhysicsServer &physics() const { return physics_; }

    // Cameras (camera2d.h): registered while in the tree; the app loop runs
    // updateCameras() after propagate(). The camera covering a screen: the last
    // registered enabled one that covers it, or none.
    void updateCameras(const ScreenLayout &layout);
    const Camera2D *cameraFor(Screen screen) const;
    void addCamera(Camera2D &camera);
    void removeCamera(Camera2D &camera);

    size_t nodeCount() const { return nodeCount_; } // as of the last process()
    const BumpAllocator &frameMemory() const { return frameMemory_; }
    const BumpAllocator &sceneMemory() const { return sceneMemory_; }
    const ScenePoolBase *firstPool() const { return pools_; } // walk with nextPool()

private:
    friend class Node;          // queueFree
    friend class ScenePoolBase; // takes slot memory from scene memory; registers itself

    static size_t countNodes(const Node &node);
    static void listNodes(Node &node, Node **list, size_t &next);
    void queueFree(Node &node);
    void releaseInstances(Node &node); // destroys the pool instances in a removed subtree
    ScenePoolBase *poolOf(const Node &instanceRoot) const;

    Node *freeQueue_[DL_FREE_QUEUE];
    int freeCount_ = 0;
    ScenePoolBase *pools_ = nullptr; // every initialised ScenePool (a linked list through the pools)
    PhysicsServer physics_;
    GuiInput gui_;
    static constexpr int MAX_CAMERAS = 8;
    Camera2D *cameras_[MAX_CAMERAS] = {};
    int cameraCount_ = 0;

    Node *root_ = nullptr;
    size_t nodeCount_ = 0;
    bool editorMode_ = false;

    LoadedScene loaded_;                    // the current scene, if loaded from data
    const SceneData *pending_ = nullptr;   // to load at the end of this frame
    const SceneData *target_ = nullptr;    // to load once the transition's "out" covers the screen
    Transition pendingTransition_;         // pending_'s: its "in" runs after the load
    TransitionPlayer transition_;

    // Scratch memory, reset at the start of every frame.
    StaticBumpAllocator<16 * 1024> frameMemory_{"frame"};
    // The current scene's nodes, reset on every scene change.
    StaticBumpAllocator<DL_SCENE_MEMORY> sceneMemory_{"scene"};
};
