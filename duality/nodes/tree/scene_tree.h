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
//
// The game has two trees, one per screen, in a SceneStage (scene_stage.h): a Dual scene
// (both screens, the default) fills the first; a Single scene (one screen, its own world)
// fills the tree of the screen it's loaded on. Each tree has its own physics, cameras,
// GUI focus and pools, so two Single scenes are separate worlds. A tree on its own (tests,
// the editor's preview) works as before.

#pragma once

#include "duality/core/memory/bump_allocator.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/tree/physics_server.h"
#include "duality/nodes/tree/gui_input.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/io/scene_loader.h"
#include "duality/nodes/tree/transition.h"

#include <cstddef>
#include <memory>

// Bytes of scene memory; a game can override it (-DDL_SCENE_MEMORY=...).
// 64 KB holds about 650 Sprite2Ds on the DS.
#ifndef DL_SCENE_MEMORY
#define DL_SCENE_MEMORY (64 * 1024)
#endif

// Bytes of frame memory: scratch space for one pass (the list of nodes process() walks).
#ifndef DL_FRAME_MEMORY
#define DL_FRAME_MEMORY (16 * 1024)
#endif

// How many queueFree() calls one frame can hold.
#ifndef DL_FREE_QUEUE
#define DL_FREE_QUEUE 128
#endif

class Camera2D;
class SceneStage;
class ScenePoolBase;
class Tween;

class SceneTree
{
public:
    // A tree with its own memory: DL_SCENE_MEMORY bytes of scene memory and 16 KB of frame
    // memory, taken from the heap once (tests, the editor's preview).
    SceneTree();
    // A tree using memory from elsewhere: a SceneStage's two trees share theirs.
    SceneTree(BumpAllocator &sceneMemory, BumpAllocator &frameMemory);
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
    // In a SceneStage it replaces the scene on the screen this tree shows (a Dual scene:
    // both screens); SceneStage::changeScene picks the screen.
    // Without a transition (a cut) the scene changes at the end of this frame;
    // with one, at the end of the frame its "out" covers the screen (transition.h).
    // A request during another transition's "out" is ignored (the first wins); a
    // cut always wins.
    void changeScene(const char *name, const Transition &transition = {});
    void changeScene(const SceneData &scene, const Transition &transition = {});
    // Called at the end of each frame (by the stage); true if a scene was loaded. The
    // screen effects of the screens it changes are reset first (screen_effects.h).
    bool applySceneChange();

    // onPaused() (lid closed) or onResumed() on every node, parents first; the app
    // loop calls it before the GUI pass on the frame the lid changes.
    void notifyLid(bool closed);
    bool hasPendingSceneChange() const { return pending_ != nullptr; }

    // The running transition: the app loop steps it once per frame after process()
    // and lays its effect over each screen's (renderer output).
    void updateTransition();
    void applyTransition(DisplayState &display, const ScreenLayout &layout)
    {
        transition_.apply(display, layout, drawnScreens());
    }
    bool transitioning() const { return transition_.active(); }

    // A tween owned by no node (tween.h): it runs until it finishes or is killed,
    // across scene changes (steps aimed at destroyed nodes are dropped).
    Tween &createTween();
    const TransitionPlayer &transition() const { return transition_; }

    // Remove the root from the tree; destroy it if it was a loaded scene.
    void unload();

    const SceneData *currentScene() const { return loaded_.scene; } // nullptr: code-built or none

    // The screen whose hardware (2D engine) this tree draws a Single scene with: Top is the
    // main engine, Bottom the sub engine. A tree on its own: Top. (Which physical screen
    // that engine shows is the stage's: SceneStage::swapScreens.)
    Screen engine() const { return engine_; }
    // The current scene is a Single one: it draws on engine() alone, in its own world.
    bool singleScreen() const { return single_; }
    // The screens this tree draws, as a Screens mask (1: Top, 2: Bottom, 3: both; 0: none).
    uint8_t drawnScreens() const;
    // `base` (the platform's) for this tree: a Single scene's world starts at (0, 0) on
    // its engine's screen; the other screen is moved out of its reach.
    ScreenLayout layoutFor(const ScreenLayout &base) const;
    // A Single scene's nodes are on its screen whatever their `screens` say: a node
    // entering the tree gets it set (Node::enterTree). Nodes without `screens`: unchanged.
    void pinScreens(Node &node) const;
    SceneStage *stage() const { return stage_; }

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
    const BumpAllocator &frameMemory() const { return *frameMemory_; }
    const BumpAllocator &sceneMemory() const { return *sceneMemory_; }
    const ScenePoolBase *firstPool() const { return pools_; } // walk with nextPool()

private:
    friend class Node;          // queueFree
    friend class ScenePoolBase; // takes slot memory from scene memory; registers itself
    friend class SceneStage;    // request(), engine_, stage_

    // changeScene without a stage: `evicts` also empties the stage's other tree first
    // (a Dual scene, or a Single one replacing a Dual one).
    void request(const SceneData &scene, const Transition &transition, bool evicts);
    void cancelRequest();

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
    bool single_ = false;          // the loaded scene is a Single one
    Screen engine_ = Screen::Top;  // set by the stage
    SceneStage *stage_ = nullptr;

    LoadedScene loaded_;                    // the current scene, if loaded from data
    const SceneData *pending_ = nullptr;   // to load at the end of this frame
    const SceneData *target_ = nullptr;    // to load once the transition's "out" covers the screen
    Transition pendingTransition_;         // pending_'s: its "in" runs after the load
    bool pendingEvicts_ = false, targetEvicts_ = false; // request(): pending_'s and target_'s
    TransitionPlayer transition_;

    // A tree on its own: its memory (the heap, once).
    std::unique_ptr<uint8_t[]> ownBlock_;
    std::unique_ptr<BumpAllocator> ownScene_, ownFrame_;
    // Scratch memory, reset at the start of every pass that needs it.
    BumpAllocator *frameMemory_;
    // The current scene's nodes, reset on every scene change.
    BumpAllocator *sceneMemory_;
};
