#include "editor/canvas/preview_scene.h"

#include "editor/canvas/preview_platform.h"
#include "editor/project/project_assets.h"
#include "duality/platform/platform.h"
#include "duality/render/screen_effects.h"
#include "duality/tools/scene_converter.h"

PreviewScene::PreviewScene()
{
    tree_.setEditorMode(true);
    renderer_.recordOwners(&owners_);
}

PreviewScene::~PreviewScene() { unload(); }

void PreviewScene::unload()
{
    try
    {
        if (tree_.root())
            tree_.unload();
    }
    catch (const EnginePanic &)
    {
        // A tree that panicked half-way through loading may not unload cleanly either;
        // nothing more can be done for it.
    }
    instanceRoots_.clear();
}

void PreviewScene::rebuild(const std::string &sceneName, const std::string &sceneText, const ProjectAssets &assets,
                           const std::vector<std::string> &sceneNames, const SceneTextSource &sources,
                           std::vector<std::string> &problems)
{
    unload(); // the old nodes point into the old bytes: they go first

    std::vector<std::string> artNames; // every texture is registered (ProjectAssets): none extra
    ConvertResult r = convertSceneForEditor(sceneText, assets.gameTypes(), sceneNames, assets.fontNames(), artNames,
                                            assets.soundNames(), assets.mapLayerNames(), sources);
    for (const std::string &e : r.errors)
        problems.push_back(e);
    if (r.bytes.empty())
        return;

    bytes_ = std::move(r.bytes);
    name_ = sceneName;
    data_ = SceneData{name_.c_str(), bytes_.data(), uint32_t(bytes_.size())};
    try
    {
        screen::reset();
        tree_.loadScene(data_);
        update();
    }
    catch (const EnginePanic &e)
    {
        problems.push_back(std::string("engine: ") + e.what());
        unload();
        return;
    }
    SceneFile file;
    std::string error;
    if (readSceneFile(sceneText, file, error))
        instanceRoots_ = instanceRootPaths(file, sources);
}

Node *PreviewScene::find(const std::string &path) const
{
    Node *root = tree_.root();
    if (!root || path.empty())
        return root;
    return root->findNode(path.c_str());
}

std::string PreviewScene::pathOf(const Node &node, const Node &root)
{
    std::string path;
    for (const Node *n = &node; n && n != &root; n = n->parent())
        path = path.empty() ? std::string(n->name()) : std::string(n->name()) + "/" + path;
    return path;
}

void PreviewScene::update()
{
    if (!tree_.root())
        return;
    tree_.propagate();
    tree_.updateCameras(platform::screenLayout());
}

void PreviewScene::renderScreens(uint32_t *top, uint32_t *bottom)
{
    owners_ = {};
    try
    {
        if (Node *root = tree_.root())
            renderer_.build(*root, platform::screenLayout(), display_);
    }
    catch (const EnginePanic &)
    {
        display_ = {}; // shown blank; the problem was reported when the scene loaded
    }
    // What present() does on a console: the label strips drawn this frame go to the tiles.
    DisplayEmulator &emulator = preview_platform::display();
    for (Screen s : {Screen::Top, Screen::Bottom})
    {
        const BgTileUpload &u = display_[s].labelTiles;
        if (u.count > 0)
            emulator.uploadBgTiles(s, BgLayer::Labels, u.first, u.source, u.count);
    }
    emulator.render(display_, top, bottom);
}
