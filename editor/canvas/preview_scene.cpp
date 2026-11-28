#include "editor/canvas/preview_scene.h"

#include "editor/canvas/preview_platform.h"
#include "editor/project/project_assets.h"
#include "duality/platform/platform.h"
#include "duality/render/screen_effects.h"
#include "duality/tools/scene_converter.h"

PreviewScene::PreviewScene() : tree_(std::make_unique<SceneTree>())
{
    tree_->setEditorMode(true);
    renderer_.recordOwners(&owners_);
}

ScreenLayout PreviewScene::layout() const { return tree_->layoutFor(platform::screenLayout()); }

PreviewScene::~PreviewScene() { unload(); }

void PreviewScene::unload()
{
    try
    {
        if (tree_->root())
            tree_->unload();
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
                           std::vector<std::string> &problems, std::optional<Engine> engine)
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
    // The engine a Single scene draws with, as the game starts (no swap): its screen's.
    const SceneSettings settings = sceneSettings(data_);
    const Engine wanted = engine ? *engine : settings.screen == Screen::Bottom ? Engine::Sub : Engine::Main;
    if (tree_->engine() != wanted)
    {
        tree_ = std::make_unique<SceneTree>(wanted);
        tree_->setEditorMode(true);
    }
    try
    {
        screen::reset();
        tree_->loadScene(data_);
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
    Node *root = tree_->root();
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
    if (!tree_->root())
        return;
    tree_->propagate();
    tree_->updateCameras(layout());
}

void PreviewScene::renderScreens(uint32_t *top, uint32_t *bottom, const PreviewScene *alongside)
{
    owners_ = {};
    try
    {
        // As the game's stage draws: each tree its engines, nothing where none draws.
        const ScreenLayout &base = platform::screenLayout();
        renderer_.beginFrame();
        Screens drawn = Screens::None, dimmed = Screens::None;
        if (Node *root = tree_->root())
        {
            renderer_.build(*root, layout(), display_, tree_->drawnScreens());
            drawn = tree_->drawnScreens();
        }
        if (alongside && alongside->root() && tree_->singleScreen())
        {
            const Screens theirs = alongside->tree().drawnScreens();
            if ((uint8_t(theirs) & uint8_t(drawn)) == 0) // the other engine only
            {
                renderer_.build(*alongside->root(), alongside->layout(), display_, theirs);
                drawn = drawn | theirs;
                dimmed = theirs;
            }
        }
        for (int e = 0; e < ENGINE_COUNT; e++)
        {
            if (!includes(drawn, Engine(e)))
                renderer_.clear(Engine(e), base, display_);
            if (includes(dimmed, Engine(e)))
                display_.screens[e].effects.brightness = -9; // the hardware's own dimming: for reference
        }
    }
    catch (const EnginePanic &)
    {
        display_ = {}; // shown blank; the problem was reported when the scene loaded
    }
    // What present() does on a console: the label strips drawn this frame go to the tiles.
    DisplayEmulator &emulator = preview_platform::display();
    for (Engine s : {Engine::Main, Engine::Sub})
    {
        const BgTileUpload &u = display_[s].labelTiles;
        if (u.count > 0)
            emulator.uploadBgTiles(s, BgLayer::Labels, u.first, u.source, u.count);
    }
    emulator.render(display_, top, bottom);
}
