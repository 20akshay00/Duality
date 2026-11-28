// SceneStage: the game's two scene trees, one per screen, and which screen each shows.
// Decided 2026-11-28; walkthrough: docs/scenes.html, section 10.
//
//     { "layout": "Single", "screen": "Bottom", "nodes": [ ... ] }    scenes/inventory.scene.json
//
//     app::stage().changeScene("inventory", Screen::Bottom); // the top screen's scene runs on
//     tree()->changeScene("level2");                        // replaces this node's scene only
//     app::stage().swapScreens();                           // the two scenes trade screens
//     app::stage().moveScene(Screen::Bottom, Screen::Top);  // the other screen's scene goes
//
// A scene's file says how much of the DS it takes ("layout", scene_data.h):
//
//   Dual    (the default) both screens, one world: the bottom screen starts at world y
//           256, as before. It fills the first tree; the other is emptied.
//   Single  one screen, its own world from (0, 0). It fills the tree of the screen it's
//           loaded on, and the other screen's scene runs on undisturbed: its own
//           physics, cameras, GUI focus, pools and state. Its nodes' `screens` are set
//           to its screen (SceneTree::pinScreens).
//
// The DS has two 2D engines, each with its own sprites, VRAM and palettes; one drives
// each screen, and a hardware bit swaps them at no cost. A tree draws with one engine
// for as long as its scene is loaded: trees()[0] the main engine, trees()[1] the sub
// engine. Moving a scene to the other screen flips the bit (DisplayState::mainOnBottom),
// so nothing is uploaded again. The stylus is on whichever tree shows the physical
// bottom screen; the d-pad's focus is one control at a time, across both trees.
//
// Memory: the two trees share one block of scene memory, the first tree's scene from
// its start, the second's from its end (BumpAllocator::shareBlock), and one block of
// frame memory: no more RAM than one tree had.
//
// Everything requested happens at the end of the frame (applyChanges): scene changes
// first, then moves and swaps.

#pragma once

#include "duality/nodes/tree/scene_tree.h"

class SceneStage
{
public:
    SceneStage();
    ~SceneStage();
    SceneStage(const SceneStage &) = delete;
    SceneStage &operator=(const SceneStage &) = delete;

    // The tree showing a screen (a Dual scene's for both).
    SceneTree &tree(Screen screen);
    // Both trees: [0] draws with the main engine, [1] with the sub engine.
    SceneTree *trees() { return trees_; }
    const SceneTree *trees() const { return trees_; }

    // The physical screen a tree shows (a Dual scene's tree: Top).
    Screen screenOf(const SceneTree &tree) const;
    // The tree that holds a Dual scene, or nullptr.
    const SceneTree *dualTree() const;

    // Replace the scene on `screen` (a Dual scene: both) at the end of this frame, or once
    // the transition's "out" covers its screens. A Single scene replacing a Dual one
    // empties the other screen.
    void changeScene(const char *name, Screen screen, const Transition &transition = {});
    void changeScene(const SceneData &scene, Screen screen, const Transition &transition = {});
    // On the scene's own screen (its file's "screen"; a Dual scene: both).
    void changeScene(const char *name, const Transition &transition = {});

    // Load a scene now (the start scene), on its file's screen.
    void loadScene(const SceneData &scene);

    // Move the Single scene on `from` to `to` (end of the frame); the scene on `to`, if
    // any, is unloaded. Panics if `from` has no Single scene.
    void moveScene(Screen from, Screen to);
    // The two screens trade scenes (a Dual scene is shown upside down).
    void swapScreens();
    // The main engine drives the bottom screen (after a swap or a move).
    bool mainOnBottom() const { return mainOnBottom_; }

    // End of the frame: every requested scene change, then the moves and swaps.
    void applyChanges();
    bool hasPendingChange() const;

    // Unload both scenes.
    void unload();

private:
    friend class SceneTree; // emptyOtherThan
    void emptyOtherThan(SceneTree &tree); // a Dual scene, or a Single one replacing one, arrives
    // The engine (tree index) that drives a physical screen now.
    int engineOn(Screen screen) const { return (screen == Screen::Top) == !mainOnBottom_ ? 0 : 1; }

    alignas(std::max_align_t) uint8_t sceneBlock_[DL_SCENE_MEMORY];
    alignas(std::max_align_t) uint8_t frameBlock_[DL_FRAME_MEMORY];
    BumpAllocator sceneLow_{"scene (main engine)", sceneBlock_, DL_SCENE_MEMORY};
    BumpAllocator sceneHigh_{"scene (sub engine)", sceneBlock_, DL_SCENE_MEMORY};
    BumpAllocator frame_{"frame", frameBlock_, DL_FRAME_MEMORY};
    SceneTree trees_[SCREEN_COUNT] = {{sceneLow_, frame_}, {sceneHigh_, frame_}};

    bool mainOnBottom_ = false;
    bool swapPending_ = false; // swapScreens or moveScene this frame
    int unloadPending_ = -1;   // moveScene: the tree whose scene the move displaces
};
