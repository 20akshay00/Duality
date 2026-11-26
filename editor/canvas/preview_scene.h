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

#pragma once

#include "editor/document/instance_paths.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/platform/pc/display_emulator.h"

#include <cstdint>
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
    // loading) goes to `problems`; the scene loads whenever its root could be made.
    void rebuild(const std::string &sceneName, const std::string &sceneText, const ProjectAssets &assets,
                 const std::vector<std::string> &sceneNames, const SceneTextSource &sources,
                 std::vector<std::string> &problems);
    void unload();

    Node *root() const { return tree_.root(); }
    SceneTree &tree() { return tree_; }
    Node *find(const std::string &path) const; // from the root; "" is the root
    static std::string pathOf(const Node &node, const Node &root);
    // Instance roots' paths (instance_paths.h), as of the last rebuild.
    const std::set<std::string> &instanceRoots() const { return instanceRoots_; }

    // Global transforms and cameras, after the canvas moved a node.
    void update();

    // Both screens as the DS shows them, DisplayEmulator::WIDTH x HEIGHT each, 0xAARRGGBB;
    // and which sprite drew each OAM entry (for picking in the screens view).
    void renderScreens(uint32_t *top, uint32_t *bottom);
    const OamOwners &owners() const { return owners_; }
    const DisplayState &display() const { return display_; }

private:
    SceneTree tree_;
    Renderer renderer_;
    DisplayState display_;
    OamOwners owners_;
    std::vector<uint8_t> bytes_; // the loaded scene's binary: node names point into it
    std::string name_;
    SceneData data_{};
    std::set<std::string> instanceRoots_;
};
