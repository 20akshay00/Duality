// SceneTree: holds the root node and runs the per-frame passes over the tree.
//
//   gui().update()  the GUI pass: focus, taps, ui_accept (gui_input.h), before process()
//   process()     calls process() on every node, parents first
//   propagate()   computes every Node2D's global transform and visibility, parents first
//   updateCameras()  each Camera2D's view, from where its target is now (camera2d.h)
//   physics().update()  the overlap pass: areaEntered / areaExited (collision.h)
//   updateScreenNotifiers()  screenEntered / screenExited (visible_on_screen_notifier2d.h)
//   applyFrees()  removes the nodes queueFree()'d this frame; frees ScenePool slots
//
// The app loop calls them once per frame, in this order, with the stage's passes between them
// (tweens, transitions, audio, rendering, scene changes); `loop()` in duality/app.cpp is the full order.
//
// The root is either a node built in code (setRoot) or a scene loaded from
// data (loadScene / changeScene), whose nodes live in the tree's scene memory.
// Loading a scene first unloads the current one: its nodes leave the tree
// (onExitTree: textures are released), are destroyed, and scene memory is
// reset in one step. Walkthrough: docs/learning/scenes.html, sections 4 and 7.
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
#include "duality/core/memory/engine_limits.h" // DL_SCENE_MEMORY, DL_FRAME_MEMORY, DL_FREE_QUEUE, DL_CAMERAS
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/physics_server.h"
#include "duality/nodes/servers/physics_server3d.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/object/group_memberships.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/io/scene_loader.h"
#include "duality/nodes/tree/transition.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/nodes/servers/raw_three_d_registers.h"

#include <cstddef>
#include <memory>
#include <optional>

/// @page SceneTree
/// The tree of nodes one screen shows: its scene, scene changes, and what the frame holds.
///
/// A node reaches its tree with `tree()` (a pointer; nullptr while the node is outside a
/// tree). Each screen has its own tree, so a scene change from a node replaces the scene on
/// that node's screen only:
///
///     tree()->changeScene("level2", Transition::fade(20));     // to black, load, back
///     tree()->changeScene(*tree()->currentScene());           // restart this scene
///     tree()->createTween().tweenProperty(*logo, "position", Vector2{128, 60}, 40);
///
/// A scene's nodes live in scene memory: 64 KB by default (about 650 Sprite2Ds); a game sets
/// another size with `-DDL_SCENE_MEMORY=...` in its Makefile. Too many nodes for it panics.

class Camera2D;
class ScreenAnchor2D;
class VisibleOnScreenNotifier2D;
class SceneStage;
class ParticlePool;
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
    // The same with memory of other sizes (the editor's preview: the game's own engine limits).
    SceneTree(Engine engine, size_t sceneBytes, size_t frameBytes);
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
    /// The root node of the scene on this tree; nullptr when nothing is loaded.
    Node *root() const { return root_; }

    // Unload the current scene (if any) and load `scene` now: its nodes are
    // built in scene memory, enter the tree, and become ready.
    void loadScene(const SceneData &scene);

    /// Replaces the scene on this screen with the scene named `name` (its file's name, without
    /// `.scene.json`).
    ///
    /// Safe to call from any node's process(), even one the change destroys. Without a
    /// transition (a cut) the scene changes at the end of this frame; with one, at the end of the
    /// frame its "out" half covers the screen, and its "in" half shows the new scene. A request
    /// during another transition's "out" is ignored (the first one wins); a cut always wins.
    /// Panics if no scene has that name.
    void changeScene(const char *name, const Transition &transition = {});
    /// Replaces the scene on this screen with `scene`, as changeScene(name) does.
    ///
    /// `*currentScene()` restarts the current scene with fresh nodes.
    void changeScene(const SceneData &scene, const Transition &transition = {});
    // The scene to load at the end of this frame, if any.
    const SceneData *pendingScene() const { return pending_; }
    // End of the frame (the stage's applyChanges): load the pending scene, if any; true if
    // one was loaded.
    bool applySceneChange();

    /// Lays this tree's screens out with another screen plan for a while; nullptr goes back to
    /// the scene's own plan.
    ///
    /// The change happens like a scene change: at the end of this frame (a cut) or once the
    /// transition's "out" half covers the screen. The next scene change brings its own scene's plan.
    void setScreenPlan(const ScreenPlan *plan, const Transition &transition = {});
    // End of the frame (the stage's applyChanges): change the plan, if one is due; true if it did.
    bool applyPlanChange();

    // onLidClosed() or onLidOpened() on every node, parents first; the app
    // loop calls it before the GUI pass on the frame the lid changes.
    void notifyLid(bool closed);
    // onPowerButton() on every node, parents first; the app loop calls it before the GUI pass on
    // the frame the DSi's power button is pressed.
    void notifyPowerButton();

    // The running transition: the app loop steps it once per frame after process()
    // and lays its effect over each screen's (renderer output).
    void updateTransition();
    void applyTransition(DisplayState &display, const ScreenLayout &layout)
    {
        transition_.apply(display, layout, drawnScreens());
    }
    /// True while a transition plays on this tree (either half).
    bool transitioning() const { return transition_.active(); }
    // This tree's scene takes no input now: its transition's "out" towards a new scene is
    // running. Whoever runs the passes mutes the input around this tree's (SceneStage).
    bool mutesInput() const { return target_ || pending_; }

    /// A new tween owned by no node: it runs until it finishes or is killed, even across scene
    /// changes (steps aimed at nodes destroyed meanwhile are dropped).
    ///
    /// A tween that belongs to one node (stopped when the node leaves) comes from the node's own
    /// createTween(). See the Tween page.
    Tween &createTween();
    const TransitionPlayer &transition() const { return transition_; }

    // Remove the root from the tree; destroy it if it was a loaded scene.
    void unload();

    /// The scene this tree shows; nullptr when its root was built in code or nothing is loaded.
    const SceneData *currentScene() const { return loaded_.scene; }

    /// Calls `visit(node)` for each node in this tree that is in `group`, in the order they joined it.
    ///
    /// Nodes outside this tree (removed, or on the other screen) are skipped. `visit` may queue
    /// nodes to be freed or take them out of the group; a node it adds to the group is visited too.
    ///
    ///     tree()->forEachInGroup("burnable", [&](Node &node) {
    ///         if (auto *bramble = node.as<Bramble>()) bramble->scorch();
    ///     });
    template <class Visit> void forEachInGroup(const char *group, Visit &&visit)
    {
        forEachInGroup(core::hashName(group), visit);
    }
    /// forEachInGroup() for the group with this ID (`core::hashName` of its name).
    template <class Visit> void forEachInGroup(uint32_t groupId, Visit &&visit)
    {
        for (int i = 0; i < GroupMemberships::count();)
        {
            const GroupMembership pair = GroupMemberships::at(i);
            if (pair.group == groupId && pair.node->tree() == this)
                visit(*pair.node);
            // Advance only if the pair is still at i: when visit removed it, or one before it,
            // the next pair has moved down to i.
            if (i < GroupMemberships::count() && GroupMemberships::at(i).node == pair.node &&
                GroupMemberships::at(i).group == pair.group)
                i++;
        }
    }
    /// Writes up to `capacity` nodes of this tree that are in `group` to `out`, in the order they
    /// joined it, and returns how many there are in all (which may be more than `capacity`).
    int nodesInGroup(const char *group, Node **out, int capacity) const
    {
        return nodesInGroup(core::hashName(group), out, capacity);
    }
    /// nodesInGroup() for the group with this ID (`core::hashName` of its name).
    int nodesInGroup(uint32_t groupId, Node **out, int capacity) const;

    /// The 2D engine this tree draws with: Main or Sub.
    ///
    /// Which physical screen (top or bottom) an engine drives can change at run time
    /// (`app::stage().swapScreens()`).
    Engine engine() const { return engine_; }
    /// True when the current scene is a single-screen one (it draws on engine() alone); false for
    /// a two-screen scene.
    bool singleScreen() const { return single_; }
    // The engines' halves this tree draws: None (nothing loaded), its engine's (a Single
    // scene), Both (a Dual scene or a root built in code).
    Screens drawnScreens() const;
    // `base` (the platform's) for this tree: a Single scene's world starts at (0, 0) on
    // its engine's half; the other half is moved out of its reach.
    ScreenLayout layoutFor(const ScreenLayout &base) const;
    // This tree's layout as of the last updateCameras() (the default one before a new scene's first).
    ScreenLayout viewLayout() const { return layoutFor(viewLayout_); }
    // A Single scene's nodes are on its engine whatever their `screens` say: a node
    // entering the tree gets it set (Node::enterTree). Nodes without `screens`: unchanged.
    void pinScreens(Node &node) const;

    // How many of its nodes are Node3Ds, and SubViewports: a tree without them needs no 3D pass
    // (SceneStage::render), which walks every node several times. Each node entering or leaving counts itself.
    int nodes3D() const { return nodes3D_; }
    int subViewports() const { return subViewports_; }
    void countNodeKind(const Node &node, int step);

    // Editor mode (the editor's preview, docs/editor-plan.md, section 4.5): nodes
    // enter the tree as usual for the engine (textures upload, cameras register),
    // but the game's hooks never run: no onEnterTree(), ready() or onExitTree(), and
    // no sound starts. The editor never calls process(). Set before loading.
    void setEditorMode(bool on) { editorMode_ = on; }
    bool editorMode() const { return editorMode_; }

    // Idle frames (docs/console-plan.md, C1), for the whole game: while on, a frame in which nothing asks
    // to run is skipped, saving battery; the screens keep their picture. Input, tweens, transitions,
    // particles, Timers, animations and coroutine waits ask by themselves. A script whose process()
    // changes things on its own (a counter, a clock read every frame) calls requestFrame() for every frame
    // it needs, or requestFrameIn(n) for one n frames from now. A scene file turns it on with the root's
    // "lowProcessorMode". Off by default.
    void setLowProcessorMode(bool on) { idle_frames::setEnabled(on); }
    bool lowProcessorMode() const { return idle_frames::enabled(); }
    void requestFrame() { idle_frames::requestFrame(); }
    void requestFrameIn(int frames) { idle_frames::requestFrameIn(frames); }

    void process();
    void propagate(); // and the moving platforms' riders (PhysicsServer::carryCharacters)
    void propagateFrom(Node &node); // again for one subtree, after a pass moved it
    void applyFrees(); // end of the frame: see Node::queueFree

    // The overlap pass (collision.h); the app loop runs physics().update()
    // after propagate().
    /// This tree's collision world: the bodies and areas of its scene, and queries on them.
    PhysicsServer &physics() { return physics_; }
    /// This tree's 3D collision world: the 3D bodies and areas of its scene, and queries on them.
    PhysicsServer3D &physics3d() { return physics3d_; }

    // The GUI pass (gui_input.h); the app loop runs gui().update() before process().
    GuiInput &gui() { return gui_; }
    const GuiInput &gui() const { return gui_; }
    const PhysicsServer &physics() const { return physics_; }
    const PhysicsServer3D &physics3d() const { return physics3d_; }

    // Cameras (camera2d.h): registered while in the tree; the app loop runs
    // updateCameras() after propagate(). The camera covering a screen: the last
    // registered enabled one that covers it, or none.
    void updateCameras(const ScreenLayout &layout);
    const Camera2D *cameraFor(Engine engine) const;
    void addCamera(Camera2D &camera);
    void removeCamera(Camera2D &camera);
    // ScreenAnchor2Ds (nodes/gui/screen_anchor2d.h): registered while in the tree; updateCameras()
    // moves each to its target after the cameras.
    void addAnchor(ScreenAnchor2D &anchor);
    void removeAnchor(ScreenAnchor2D &anchor);
    // VisibleOnScreenNotifier2Ds: registered while in the tree. The app loop runs updateScreenNotifiers()
    // after the overlap pass; it emits their signals, whose handlers may remove any of them.
    void updateScreenNotifiers();
    void addScreenNotifier(VisibleOnScreenNotifier2D &notifier);
    void removeScreenNotifier(VisibleOnScreenNotifier2D &notifier);

    /// The number of nodes in the tree, as of the last frame's process pass.
    size_t nodeCount() const { return nodeCount_; }
    const BumpAllocator &frameMemory() const { return *frameMemory_; }
    /// The scene memory: `sceneMemory().used()` is the bytes the current scene's nodes take, of
    /// DL_SCENE_MEMORY (default 64 KB).
    const BumpAllocator &sceneMemory() const { return *sceneMemory_; }
    const ScenePoolBase *firstPool() const { return pools_; } // walk with nextPool()

    /// The frame's 3D commands, the raw level beneath the 3D nodes (docs/learning/3d.html, section 4b):
    /// what is added during process() is drawn this frame. Emptied at the start of every frame.
    /// nullptr on a tree that doesn't draw with the main engine (only it shows 3D), or that has no
    /// stage (the editor's preview). With the dual-screen VRAM recipe ("3DDual") the two screens'
    /// trees take turns: each gets the list every other frame (its 3D runs at 30 fps). With "3DMultipass"
    /// one list draws two frames (each half of the screen), so it is handed out every other frame too.
    ///
    /// What a node adds here is gone the next frame, so one that draws while the game is paused or slowed
    /// has its `processMode` at `Always`.
    ///
    ///     if (GeometryList *gx = tree()->geometry()) { gx->begin(GxPrimitive::Triangles); ... }
    GeometryList *geometry();
    /// The 3D registers as the hardware takes them, beneath ScreenEnvironment's 3D group
    /// (docs/learning/3d.html, section 5i): asked for during process(), they replace this frame's (the
    /// environment's are not set). nullptr where geometry() is.
    ///
    ///     if (RawThreeDRegisters *raw = tree()->rawThreeD()) raw->swap.manualSort = true;
    RawThreeDRegisters *rawThreeD();
    // The particles this tree's Particles3D nodes draw from: the stage's, or one set here (a tree with no
    // stage: tests, the editor's preview). nullptr: none, and particles stay empty.
    ParticlePool *particlePool();
    void setParticlePool(ParticlePool *pool) { particlePool_ = pool; }

private:
    friend class Node;          // queueFree
    friend class ScenePoolBase; // takes slot memory from scene memory; registers itself
    friend class SceneStage;    // requestScene, cancelRequest
    friend class TileMapLayer;  // takes a changeable map's cells from scene memory

    // changeScene's request for this tree, once the stage (if any) has chosen it.
    void requestScene(const SceneData &scene, const Transition &transition);
    void cancelRequest(); // a requested scene won't come (the stage empties this tree)

    // Calls `callback` on every node in the tree, parents first, from a list made first (a
    // callback may add or remove nodes; one removed meanwhile is skipped).
    void callOnEveryNode(void (Node::*callback)());
    static size_t countNodes(const Node &node);
    static void listNodes(Node &node, Node **list, size_t &next);
    // The nodes that run this frame (pausing.h); `inherited`: the mode in force above `node`.
    static void listRunning(Node &node, ProcessMode inherited, uint32_t running, Node **list, size_t &next);
    void queueFree(Node &node);
    void releaseInstances(Node &node); // destroys the pool instances in a removed subtree
    ScenePoolBase *poolOf(const Node &instanceRoot) const;

    uint16_t languageRevision_ = 0; // translation::revision() as of the last language pass
    Node *freeQueue_[DL_FREE_QUEUE];
    int freeCount_ = 0;
    ScenePoolBase *pools_ = nullptr; // every initialised ScenePool (a linked list through the pools)
    PhysicsServer physics_;
    PhysicsServer3D physics3d_;
    GuiInput gui_;
    static constexpr int MAX_CAMERAS = DL_CAMERAS;
    Camera2D *cameras_[MAX_CAMERAS] = {};
    ScreenAnchor2D *anchors_ = nullptr; // a list through ScreenAnchor2D::nextAnchor
    VisibleOnScreenNotifier2D *notifiers_ = nullptr;    // a list through nextNotifier_
    VisibleOnScreenNotifier2D *nextToCheck_ = nullptr;  // updateScreenNotifiers: the one after this
    int cameraCount_ = 0;
    ScreenLayout viewLayout_;

    Node *root_ = nullptr;
    size_t nodeCount_ = 0;
    int nodes3D_ = 0, subViewports_ = 0;
    bool editorMode_ = false;
    bool single_ = false;           // the loaded scene is a Single one
    Engine engine_ = Engine::Main;
    ParticlePool *particlePool_ = nullptr;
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
