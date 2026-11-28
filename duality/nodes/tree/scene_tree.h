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
// One tree per screen. The game has two, one per 2D engine, in a SceneStage
// (scene_stage.h), which decides everything that concerns both: which tree a scene goes
// to, emptying the other, screen effects, input muting, swaps. A tree knows only its own
// scene, its engine, and that its changeScene goes through the stage. A node's tree()
// is its screen's; app::stage() is both. A tree on its own (tests, the editor's preview)
// has no stage and the main engine.
//
// Godot has one global SceneTree and gives each sub-world (physics space, active camera,
// GUI focus) to a Viewport. Here the tree of each screen owns its world itself, and the
// stage plays the global part (the frame's passes, scene changes): the DS has two
// engines with separate hardware, and each screen's scene changes on its own.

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
#include <optional>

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
    // A tree on its own, with its own memory: DL_SCENE_MEMORY bytes of scene memory and
    // DL_FRAME_MEMORY of frame memory, taken from the heap once (tests, the editor's preview).
    SceneTree();
    // The same, drawing a Single scene with `engine` (the editor's preview of a bottom-screen scene).
    explicit SceneTree(Engine engine);
    // A stage's tree: memory from the stage (its two trees share it), the engine it draws
    // with, and the stage its scene changes go through.
    SceneTree(BumpAllocator &sceneMemory, BumpAllocator &frameMemory, Engine engine, SceneStage &stage);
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
    // In a stage it replaces the scene on the screen this tree shows (SceneStage::changeScene).
    // Without a transition (a cut) the scene changes at the end of this frame;
    // with one, at the end of the frame its "out" covers the screen (transition.h).
    // A request during another transition's "out" is ignored (the first wins); a
    // cut always wins.
    void changeScene(const char *name, const Transition &transition = {});
    void changeScene(const SceneData &scene, const Transition &transition = {});
    // The scene to load at the end of this frame, if any.
    const SceneData *pendingScene() const { return pending_; }
    // End of the frame (the stage's applyChanges): load the pending scene, if any; true if
    // one was loaded.
    bool applySceneChange();

    // Lay this tree's screens out for another screen plan (platform/screen_plan.h), for a while:
    // `plan`, or the scene's own again (nullptr). Like a scene change, at the end of the frame the
    // transition's "out" covers the screens (a cut: at the end of this one): everything on them is
    // uploaded again into the new layout, unseen. The next scene change brings its scene's plan.
    void setScreenPlan(const ScreenPlan *plan, const Transition &transition = {});
    // End of the frame (the stage's applyChanges): change the plan, if one is due; true if it did.
    bool applyPlanChange();

    // onPaused() (lid closed) or onResumed() on every node, parents first; the app
    // loop calls it before the GUI pass on the frame the lid changes.
    void notifyLid(bool closed);

    // The running transition: the app loop steps it once per frame after process()
    // and lays its effect over each screen's (renderer output).
    void updateTransition();
    void applyTransition(DisplayState &display, const ScreenLayout &layout)
    {
        transition_.apply(display, layout, drawnScreens());
    }
    bool transitioning() const { return transition_.active(); }
    // This tree's scene takes no input now: its transition's "out" towards a new scene is
    // running. Whoever runs the passes mutes the input around this tree's (SceneStage).
    bool mutesInput() const { return target_ || pending_; }

    // A tween owned by no node (tween.h): it runs until it finishes or is killed,
    // across scene changes (steps aimed at destroyed nodes are dropped).
    Tween &createTween();
    const TransitionPlayer &transition() const { return transition_; }

    // Remove the root from the tree; destroy it if it was a loaded scene.
    void unload();

    const SceneData *currentScene() const { return loaded_.scene; } // nullptr: code-built or none

    // The 2D engine this tree draws a Single scene with (a tree on its own: the main one).
    // Which physical screen that engine drives is the stage's (SceneStage::engineOn).
    Engine engine() const { return engine_; }
    // The current scene is a Single one: it draws with engine() alone, in its own world.
    bool singleScreen() const { return single_; }
    // The engines' halves this tree draws: None (nothing loaded), its engine's (a Single
    // scene), Both (a Dual scene or a root built in code).
    Screens drawnScreens() const;
    // `base` (the platform's) for this tree: a Single scene's world starts at (0, 0) on
    // its engine's half; the other half is moved out of its reach.
    ScreenLayout layoutFor(const ScreenLayout &base) const;
    // A Single scene's nodes are on its engine whatever their `screens` say: a node
    // entering the tree gets it set (Node::enterTree). Nodes without `screens`: unchanged.
    void pinScreens(Node &node) const;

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
    const Camera2D *cameraFor(Engine engine) const;
    void addCamera(Camera2D &camera);
    void removeCamera(Camera2D &camera);

    size_t nodeCount() const { return nodeCount_; } // as of the last process()
    const BumpAllocator &frameMemory() const { return *frameMemory_; }
    const BumpAllocator &sceneMemory() const { return *sceneMemory_; }
    const ScenePoolBase *firstPool() const { return pools_; } // walk with nextPool()

private:
    friend class Node;          // queueFree
    friend class ScenePoolBase; // takes slot memory from scene memory; registers itself
    friend class SceneStage;    // requestScene, cancelRequest

    // changeScene's request for this tree, once the stage (if any) has chosen it.
    void requestScene(const SceneData &scene, const Transition &transition);
    void cancelRequest(); // a requested scene won't come (the stage empties this tree)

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
    bool single_ = false;           // the loaded scene is a Single one
    Engine engine_ = Engine::Main;
    SceneStage *stage_ = nullptr;   // where changeScene goes, if anywhere

    LoadedScene loaded_;                    // the current scene, if loaded from data
    const SceneData *pending_ = nullptr;   // to load at the end of this frame
    const SceneData *target_ = nullptr;    // to load once the transition's "out" covers the screen
    Transition pendingTransition_;         // pending_'s: its "in" runs after the load
    TransitionPlayer transition_;
    // A screen plan change (setScreenPlan): wanted once the transition covers (planTarget_),
    // due at the end of this frame (planPending_); the plan, or the scene's own.
    ScreenPlan requestedPlan_;
    bool useScenePlan_ = false, planTarget_ = false, planPending_ = false;
    static const ScreenPlan &standardPlan();

    struct OwnMemory;                    // a tree on its own: its memory (the heap, once)
    std::unique_ptr<OwnMemory> own_;
    // Scratch memory, reset at the start of every pass that needs it.
    BumpAllocator *frameMemory_;
    // The current scene's nodes, reset on every scene change.
    BumpAllocator *sceneMemory_;
};
