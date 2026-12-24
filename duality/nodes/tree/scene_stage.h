// SceneStage: the game's two scene trees, one per 2D engine, and which physical screen
// each engine drives. Decided 2026-11-28; walkthrough: docs/learning/scenes.html, section 10.
//
//     { "layout": "Single", "screen": "Bottom", "nodes": [ ... ] }    scenes/inventory.scene.json
//
//     app::stage().changeScene("inventory", Screen::Bottom);     // the top screen's scene runs on
//     tree()->changeScene("level2");                             // replaces this node's scene only
//     app::stage().swapScreens(Transition::fade(12));            // the two scenes trade screens
//     app::stage().moveScene(Screen::Bottom, Screen::Top);       // the other screen's scene goes
//     app::stage().changeScenes("level1", "map", Transition::fade(20)); // both, in step
//
// A scene's file says how much of the DS it takes ("layout", scene_data.h):
//
//   Dual    (the default) both screens, one world: the bottom screen starts at world y
//           256. It fills the main engine's tree; the other is emptied.
//   Single  one screen, its own world from (0, 0). It fills the tree of the engine that
//           drives the screen it's loaded on, and the other screen's scene runs on
//           undisturbed: its own physics, cameras, GUI focus, pools and state. Its nodes'
//           `screens` are set to its engine as they enter (SceneTree::pinScreens).
//
// Engines and screens (platform/display_state.h): each engine has its own sprites, VRAM
// and palettes, and a hardware bit decides which screen it drives. A tree draws with one
// engine for as long as its scene is loaded, so moving a scene to the other screen, or
// swapping the two, flips the bit (DisplayState::mainOnBottom): nothing is uploaded
// again. Only this class's API speaks of physical screens; it maps them with engineOn().
//
// What concerns both trees is decided here, never in a tree:
//   - which tree a requested scene goes to, and emptying the other (a Dual scene comes,
//     or one goes);
//   - screen effects: reset for the engines a scene change touches;
//   - the VRAM recipe (platform/vram_recipe.h): the main engine's tree applies its scene's when
//     it loads; setVramRecipe overrides it for a while, under the stage's transition;
//   - input: muted around a tree's GUI and process passes while its own transition
//     closes, or the stage's (a move's or swap's, over both screens); the stylus goes
//     to the tree on the bottom screen; one focused control across both (GuiInput::pairWith).
//
// Memory: the two trees share one block of scene memory, the main engine's tree from its
// start, the sub engine's from its end (BumpAllocator::shareBlock), and one block of
// frame memory: no more RAM than one tree had.
//
// Everything requested happens at the end of the frame (applyChanges): scene changes
// first, then moves and swaps. With a transition: a scene change once its tree's "out"
// covers its screens; a move or a swap once the stage's covers both, and it opens after.

#pragma once

#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/3d/particles/particle_pool.h"

#include <optional>

// DL_GEOMETRY_WORDS, DL_GEOMETRY_CALLS and DL_PARTICLES (a layer that finds no room thins out):
// core/memory/engine_limits.h.

/// @page Pausing
/// Stopping the world while a menu stays alive, a hit-stop, and slow motion.
///
///     app::stage().setPaused(true);     // from the next frame on, only the menu runs
///     app::stage().freezeFor(6);        // a hit lands: the world holds still for 6 frames
///     app::stage().setSlowMotion(3);    // the world runs on one frame in 3; 1 is normal speed
///
/// Each node's `processMode` says what a pause does to it. Left alone, every node stops. Set the pause
/// menu's root to `WhenPaused`, and the node that opens it to `Always`; the nodes below follow their
/// parent. Make the menu a focus scope (`focusScope`), so that it takes the d-pad when it is shown:
///
///     void process() override                        // on a node whose processMode is Always
///     {
///         if (input::pressed("pause"))
///         {
///             menu->visible = !app::stage().paused();
///             app::stage().setPaused(menu->visible);
///         }
///     }
///
/// A node that stops keeps its place and its picture. Its `process()` doesn't run; its animation,
/// Timers, particles, tweens and coroutines wait with it, and an area's signals wait too. Music and
/// sounds that have started play on, transitions run, and a signal still calls the node, so a coroutine
/// waiting for the menu's signal goes on. The calls for the lid, the power button and the language reach every node.
///
/// Buttons pressed during a hit-stop, or on a frame that slow motion skips, are kept for the next frame
/// the node runs. Buttons pressed during a pause are not: the press that closes the menu doesn't also
/// make the player jump. Buttons and other controls answer during a hit-stop and in slow motion.
///
/// The pause, a hit-stop and slow motion belong to the game, not to the scene: they last through a scene
/// change. A menu that leaves for the title screen calls `setPaused(false)` as well.
///
/// In a wireless game the consoles run in step, so pause on input that all of them have received,
/// never on one console's own button.

class SceneStage
{
public:
    SceneStage();
    SceneStage(const SceneStage &) = delete;
    SceneStage &operator=(const SceneStage &) = delete;

    // --- Screens and trees ----------------------------------------------------------------

    // The engine that drives a physical screen now.
    Engine engineOn(Screen screen) const
    {
        return (screen == Screen::Top) != mainOnBottom_ ? Engine::Main : Engine::Sub;
    }
    // The physical screen an engine drives now.
    Screen screenOf(Engine engine) const
    {
        return (engine == Engine::Main) != mainOnBottom_ ? Screen::Top : Screen::Bottom;
    }
    // The physical screen a tree shows (a Dual scene's tree: Top, and both).
    Screen screenOf(const SceneTree &tree) const;
    // The tree showing a screen (a Dual scene's for both).
    SceneTree &tree(Screen screen);
    SceneTree &tree(Engine engine) { return trees_[int(engine)]; }
    const SceneTree &tree(Engine engine) const { return trees_[int(engine)]; }
    // The tree that holds a Dual scene (or a root built in code), or nullptr.
    const SceneTree *dualTree() const;
    // The main engine drives the bottom screen (after a swap or a move).
    bool mainOnBottom() const { return mainOnBottom_; }

    // --- Requests (all happen at the end of the frame) --------------------------------------

    // Replace the scene on `screen` (a Dual scene: both) once the transition's "out"
    // covers its screens. A Single scene replacing a Dual one empties the other screen.
    void changeScene(const char *name, Screen screen, const Transition &transition = {});
    void changeScene(const SceneData &scene, Screen screen, const Transition &transition = {});
    // On the scene's own screen (its file's "screen"; a Dual scene: both).
    void changeScene(const char *name, const Transition &transition = {});
    // Both screens at once: two Single scenes under one transition (their "out"s run in step).
    void changeScenes(const char *top, const char *bottom, const Transition &transition = {});

    // Move the Single scene on `from` to `to`; the scene on `to`, if any, is unloaded.
    // Panics if `from` has no Single scene.
    void moveScene(Screen from, Screen to, const Transition &transition = {});
    // The two screens trade scenes (a Dual scene is shown upside down).
    // During another move's or swap's "out", a request is ignored (the first wins).
    void swapScreens(const Transition &transition = {});

    // Lay `screen`'s scene's screens out for another screen plan for a while (`plan`), or its own
    // again (nullptr): SceneTree::setScreenPlan, on the tree showing that screen (a Dual scene: both).
    void setScreenPlan(Screen screen, const ScreenPlan *plan, const Transition &transition = {})
    {
        tree(screen).setScreenPlan(plan, transition);
    }
    // Map the console's VRAM banks by another recipe (platform/vram_recipe.h) for a while
    // (`recipe`), or by the main engine's scene's own again (nullptr), once the stage's
    // transition covers both screens. Lasts until the main engine's tree loads its next scene
    // (whose recipe then applies). Both screens are laid out again and everything in VRAM
    // uploaded again; panics if a screen's plan doesn't fit the recipe.
    void setVramRecipe(const VramRecipe *recipe, const Transition &transition = {});

    // Load a scene now (the start scene), on its file's screen, or a Single one on `screen`.
    void loadScene(const SceneData &scene);
    void loadScene(const SceneData &scene, Screen screen);
    // Unload both scenes.
    void unload();

    // --- Pausing (nodes/tree/pausing.h: what each node does) ----------------------------------

    /// Stops the pausable nodes on both screens, from the next frame until setPaused(false).
    void setPaused(bool paused) { pausing::setPaused(paused); }
    /// Whether the game is paused, as last set.
    bool paused() const { return pausing::paused(); }
    /// A hit-stop: the pausable nodes hold still for the next `frames` frames.
    ///
    /// During another one, the longer of the two counts. It leaves paused() alone, and it waits while the
    /// game is paused.
    void freezeFor(int frames) { pausing::freezeFor(frames); }
    /// Slow motion: the pausable nodes run on one frame in `everyNthFrame`; 1 is normal speed.
    ///
    /// At 2 the world moves 30 times a second, at 4 only 15.
    void setSlowMotion(int everyNthFrame) { pausing::setSlowMotion(everyNthFrame); }
    /// The slow motion in force: 1 at normal speed.
    int slowMotion() const { return pausing::slowMotion(); }

    // --- The frame's passes over both trees (the app loop, in this order) -------------------

    void notifyLid(bool closed);
    void notifyPowerButton();
    void updateGui(const ScreenLayout &base); // the stylus to the bottom screen's tree
    void process();
    void updateTransitions();
    void propagate(const ScreenLayout &base); // and the cameras
    void updatePhysics();
    void applyFrees();
    // Both engines' DisplayState: each tree's halves, nothing where no tree draws, then
    // the trees' transitions and the stage's over them, and the engines' screens.
    void render(Renderer &renderer, const ScreenLayout &base, DisplayState &display);
    // End of the frame: every requested scene change, then a move or swap.
    void applyChanges();

    // The frame's 3D command list (SceneTree::geometry: the main engine's tree hands it out):
    // emptied by process(), finished by render() and handed to the display.
    GeometryList &geometry() { return geometry_; }
    const GeometryList &geometry() const { return geometry_; }
    // What the 3D renderer found for the last list built (the monitor reads `culled`).
    const renderer_3d::Frame3D &frame3D() const { return frame3D_; }
    // Tooling (the PC host's monitor): a record of which node each of the list's calls draws,
    // filled while lists are built. The game sets none.
    void recordCallOwners(renderer_3d::CallOwners owners) { callOwners_ = owners; }
    // The particles every Particles3D on the stage draws from (SceneTree::particlePool).
    ParticlePool &particlePool() { return particlePool_; }
    const ParticlePool &particlePool() const { return particlePool_; }
    // The engine whose tree draws this frame's 3D: the main engine's, or with the dual-screen VRAM
    // recipe each engine's every other frame (decided by process(); docs/learning/3d.html section 6).
    Engine threeDEngine() const { return threeDEngine_; }
    // Multipass (the 3DMultipass recipe): this frame draws the right half of the last frame's list, so
    // the 3D nodes and raw users add nothing (SceneTree::geometry and rawThreeD are nullptr).
    bool drawsSecondHalf() const { return half_ == ScreenHalf::Right; }
    // The raw 3D registers (SceneTree::rawThreeD): asking marks them used for this frame.
    RawThreeDRegisters &rawThreeD()
    {
        rawThreeDUsed_ = true;
        return rawThreeD_;
    }

    // A move's or swap's transition: running, and closing (both scenes' input muted).
    bool transitioning() const { return transition_.active(); }
    bool closing() const { return transition_.phase() == TransitionPlayer::Phase::Out; }
    // This tree's scene takes no input now (its transition's "out", or the stage's).
    bool mutesInput(const SceneTree &tree) const { return tree.mutesInput() || closing(); }

private:
    // A move or a swap: the engines trade screens; a move first unloads the scene on the
    // screen it moves to.
    struct EngineSwap
    {
        bool requested = false;
        std::optional<Engine> unloads;
    };

    // A VRAM recipe change (setVramRecipe): the recipe, or the main engine's scene's own.
    struct RecipeChange
    {
        bool requested = false;
        bool scenesOwn = false;
        VramRecipe recipe;
    };
    void applyRecipeChange();
    // The 3D engine's tree's picture this frame: its scene's, or with SubViewports (the 3DViewport
    // recipe) a viewport's on the frame after each scene frame, the viewports wanting one in turn.
    renderer_3d::Frame3D build3D(Node &root, ThreeDState &out);

    // Before `tree` loads `incoming`: empty the other tree if either is a Dual scene.
    void makeRoomFor(SceneTree &tree, const SceneData &incoming);
    // Run `pass` over each tree with the input muted as that tree's scene should see it.
    template <class Pass>
    void withInputOf(Pass pass);

    alignas(std::max_align_t) uint8_t sceneBlock_[DL_SCENE_MEMORY];
    alignas(std::max_align_t) uint8_t frameBlock_[DL_FRAME_MEMORY];
    BumpAllocator sceneMain_{"scene (main engine)", sceneBlock_, DL_SCENE_MEMORY};
    BumpAllocator sceneSub_{"scene (sub engine)", sceneBlock_, DL_SCENE_MEMORY};
    BumpAllocator frame_{"frame", frameBlock_, DL_FRAME_MEMORY};
    SceneTree trees_[ENGINE_COUNT] = {{sceneMain_, frame_, Engine::Main, *this},
                                      {sceneSub_, frame_, Engine::Sub, *this}};
    // Its own memory, not frame memory: it must last from process() until present() (the DS's DMA
    // reads it while the CPU waits for VBlank).
    uint32_t geometryWords_[DL_GEOMETRY_WORDS];
    GeometryCall geometryCalls_[DL_GEOMETRY_CALLS];
    GeometryList geometry_{geometryWords_, DL_GEOMETRY_WORDS, geometryCalls_, DL_GEOMETRY_CALLS};
    Particle particleStore_[DL_PARTICLES];
    ParticlePool particlePool_;
    renderer_3d::Frame3D frame3D_; // what the 3D renderer found for the list being built
    renderer_3d::CallOwners callOwners_; // tooling's record (recordCallOwners); none in a game
    RawThreeDRegisters rawThreeD_; // the main engine's scene's raw 3D registers
    bool rawThreeDUsed_ = false;   // asked for this frame
    Engine threeDEngine_ = Engine::Main;
    ScreenHalf half_ = ScreenHalf::Whole; // with multipass, the half this frame draws (process())
    bool viewportFrame_ = false; // the last list drew a SubViewport's picture
    int nextViewport_ = 0;       // the one asked first next time

    bool mainOnBottom_ = false;
    EngineSwap pendingSwap_;       // at the end of this frame
    EngineSwap targetSwap_;        // once the stage's transition covers both screens
    RecipeChange pendingRecipe_;   // likewise
    RecipeChange targetRecipe_;
    Transition pendingTransition_; // its "in", after the swap or recipe change
    TransitionPlayer transition_;
};
