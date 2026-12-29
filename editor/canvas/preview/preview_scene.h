// PreviewScene: the open scene in the real engine, for the canvas to draw and pick
// from (docs/editor-plan.md, section 7.3: "the preview tree").
//
// The scene file's text is converted in the editor's mode (convertSceneForEditor:
// game types as their engine bases) and loaded into a SceneTree in editor mode (no
// game code runs: no ready(), no process(), no sound). Textures, fonts and maps come
// from ProjectAssets. The tree is rebuilt whenever the document changes; during a drag
// the canvas moves the live node instead, and rebuilds once the drag ends.
//
// The engine has globals (texture uploads, scene memory) and assumes one tree, so the
// editor keeps one PreviewScene: the visible tab's.
//
// The screens view uses the engine's own Renderer and the display emulator
// (preview_platform.h): exactly the DS's two screens, with the hardware's limits.
//
// A one-screen (Single) scene is loaded into a tree drawing with its screen's engine (the
// main one for the top screen, the sub one for the bottom, as the game starts), in its own
// world (SceneTree::layoutFor). The screens view can show a second PreviewScene, the scene
// chosen to go alongside it, dimmed on the other screen: for reference only.
//
// 3D (3D-12): the main engine's tree's 3D nodes go into the preview's own GeometryList, as the
// game's stage does (SceneStage::render): the screens view shows the DS's 3D picture. Which node
// each of the list's calls draws is kept (callOwner), so a click on a 3D pixel selects its mesh.
// The editor's free 3D view (view_3d_renderer.h) builds its own list from the same tree.

#pragma once

#include "editor/document/scene_queries/instance_paths.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/display_emulator.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class ProjectAssets;

class PreviewScene
{
public:
    PreviewScene();
    ~PreviewScene();
    PreviewScene(const PreviewScene &) = delete;
    PreviewScene &operator=(const PreviewScene &) = delete;

    // Converts and loads `sceneText`. Every problem (conversion, or an engine panic while
    // loading) goes to `problems`, or only the engine's until the game's types are known; the scene loads whenever its root could be made. A Single
    // scene draws with its file's screen's engine, or `engine` if given (the scene alongside).
    void rebuild(const std::string &sceneName, const std::string &sceneText, const ProjectAssets &assets,
                 const std::vector<std::string> &sceneNames, const SceneTextSource &sources,
                 std::vector<std::string> &problems, std::optional<Engine> engine = std::nullopt);
    void unload();
    // The game's scene and frame memory (its engine limits): the next rebuild makes a tree of those
    // sizes, so a scene previews when it fits the game, not the engine's defaults.
    void setTreeMemory(size_t sceneBytes, size_t frameBytes);

    Node *root() const { return tree_->root(); }
    SceneTree &tree() { return *tree_; }
    const SceneTree &tree() const { return *tree_; }
    // The world's layout for this scene: a Single scene's screen at (0, 0).
    ScreenLayout layout() const;
    Node *find(const std::string &path) const; // from the root; "" is the root
    static std::string pathOf(const Node &node, const Node &root);
    // Instance roots' paths (instance_paths.h), as of the last rebuild.
    const std::set<std::string> &instanceRoots() const { return instanceRoots_; }

    // Global transforms and cameras, after the canvas moved a node.
    void update();
    // One more after every rebuild, unload and update(): the views draw again only when it moved.
    // Whoever changes the tree's nodes calls update(), or the pictures stay as they were.
    uint64_t changes() const { return changes_; }

    // Both screens as the DS shows them, DisplayEmulator::WIDTH x HEIGHT each, 0xAARRGGBB;
    // and which sprite drew each OAM entry (for picking in the screens view). `alongside`,
    // a Single scene on the other engine, is drawn there dimmed.
    void renderScreens(uint32_t *top, uint32_t *bottom, const PreviewScene *alongside = nullptr);
    const OamOwners &owners() const { return owners_; }
    const DisplayState &display() const { return display_; }
    // The node a call of the last screens frame's 3D list drew (nullptr: none, or not a mesh).
    const Node *callOwner(int call) const;
    // Whether the scene has any 3D node (it opens in the 3D view).
    bool hasThreeD() const;

private:
    std::unique_ptr<SceneTree> tree_; // remade when the scene's engine or the memory sizes change
    size_t sceneBytes_ = DL_SCENE_MEMORY, frameBytes_ = DL_FRAME_MEMORY;           // asked for
    size_t treeSceneBytes_ = DL_SCENE_MEMORY, treeFrameBytes_ = DL_FRAME_MEMORY;   // tree_'s
    // The main engine's 3D picture into geometry_ (renderScreens).
    renderer_3d::Frame3D buildThreeD(const Node &root);
    std::vector<uint32_t> geometryWords_;
    std::vector<GeometryCall> geometryCalls_;
    std::unique_ptr<GeometryList> geometry_;
    std::vector<const Node *> callOwners_;

    Renderer renderer_;
    DisplayState display_;
    OamOwners owners_;
    std::vector<uint8_t> bytes_; // the loaded scene's binary: node names point into it
    std::string name_;
    SceneData data_{};
    std::set<std::string> instanceRoots_;
    uint64_t changes_ = 0;
};
