#include "editor/canvas/preview/preview_scene.h"

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/tree/scene_stage.h" // DL_GEOMETRY_WORDS, DL_GEOMETRY_CALLS
#include "duality/platform/platform.h"
#include "duality/render/2d/screen_effects.h"
#include "editor/canvas/preview/preview_platform.h"
#include "editor/project/node_types/project_assets.h"

PreviewScene::PreviewScene()
    : tree_(std::make_unique<SceneTree>()), geometryWords_(DL_GEOMETRY_WORDS), geometryCalls_(DL_GEOMETRY_CALLS),
      geometry_(std::make_unique<GeometryList>(geometryWords_.data(), int(geometryWords_.size()), geometryCalls_.data(),
                                               int(geometryCalls_.size()))),
      callOwners_(DL_GEOMETRY_CALLS, nullptr)
{
    tree_->setEditorMode(true);
    renderer_.recordOwners(&owners_);
}

const Node *PreviewScene::callOwner(int call) const
{
    return call >= 0 && call < geometry_->callCount() && call < int(callOwners_.size()) ? callOwners_[size_t(call)]
                                                                                       : nullptr;
}

namespace {
bool anyThreeD(const Node &node)
{
    if (node.as<Node3D>())
        return true;
    for (const Node &child : node.children())
        if (anyThreeD(child))
            return true;
    return false;
}
} // namespace

bool PreviewScene::hasThreeD() const { return root() && anyThreeD(*root()); }

renderer_3d::Frame3D PreviewScene::buildThreeD(const Node &root)
{
    std::fill(callOwners_.begin(), callOwners_.end(), nullptr);
    return renderer_3d::build(root, *geometry_, display_.threeD, nullptr,
                              renderer_3d::CallOwners{callOwners_.data(), int(callOwners_.size())});
}

ScreenLayout PreviewScene::layout() const { return tree_->layoutFor(platform::screenLayout()); }

PreviewScene::~PreviewScene() { unload(); }

void PreviewScene::unload()
{
    changes_++;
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

void PreviewScene::setTreeMemory(size_t sceneBytes, size_t frameBytes)
{
    sceneBytes_ = sceneBytes;
    frameBytes_ = frameBytes;
}

void PreviewScene::rebuild(const std::string &sceneName, const std::string &sceneText, const ProjectAssets &assets,
                           const std::vector<std::string> &sceneNames, const SceneTextSource &sources,
                           std::vector<std::string> &problems, std::optional<Engine> engine)
{
    unload(); // the old nodes point into the old bytes: they go first

    std::vector<std::string> artNames; // every texture is registered (ProjectAssets): none extra
    ConvertResult r = convertSceneForEditor(sceneText, assets.gameTypes(), sceneNames, assets.fontNames(), artNames,
                                            assets.soundNames(), assets.mapLayerNames(), sources);
    // Before the game's first build its types, and the textures its code draws, are all unknown: a complaint
    // for each says nothing about the scene. A file that is no scene at all is still reported.
    if (assets.hasGameTypes() || r.bytes.empty())
        problems.insert(problems.end(), r.errors.begin(), r.errors.end());
    if (r.bytes.empty())
        return;

    bytes_ = std::move(r.bytes);
    name_ = sceneName;
    data_ = SceneData{name_.c_str(), bytes_.data(), uint32_t(bytes_.size())};
    // The engine a Single scene draws with, as the game starts (no swap): its screen's.
    const SceneSettings settings = sceneSettings(data_);
    const Engine wanted = engine ? *engine : settings.screen == Screen::Bottom ? Engine::Sub : Engine::Main;
    if (tree_->engine() != wanted || treeSceneBytes_ != sceneBytes_ || treeFrameBytes_ != frameBytes_)
    {
        tree_ = std::make_unique<SceneTree>(wanted, sceneBytes_, frameBytes_);
        treeSceneBytes_ = sceneBytes_;
        treeFrameBytes_ = frameBytes_;
        tree_->setEditorMode(true);
    }
    try
    {
        // A scene loaded beside another (on the engine asked for) resets only its own engine's effects.
        if (engine)
            screen::reset(wanted);
        else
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
    changes_++;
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
        // 3D first, as the stage does: the main engine's tree's (this one's, or the scene's beside it).
        geometry_->clear();
        display_.threeD = ThreeDState{};
        renderer_3d::Frame3D frame3D;
        const PreviewScene *threeD = tree_->engine() == Engine::Main ? this
                                     : alongside && alongside->tree().engine() == Engine::Main ? alongside
                                                                                               : nullptr;
        if (threeD && threeD->root())
            frame3D = buildThreeD(*threeD->root());
        renderer_.setGeometry(geometry_.get()); // sprites may become quads (docs/learning/3d.html 5g)
        renderer_.setToonTableTaken(frame3D.table != renderer_3d::ShadeTable::None);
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
        renderer_.emitQuads(*geometry_);
        GxSwap swap;
        swap.manualSort = renderer_.quads().count() > 0;
        swap.wBuffer = frame3D.wBuffer;
        geometry_->finish(swap);
        display_.threeD.geometry = geometry_.get();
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
    emulator.commitFrame(display_); // the frame's queued VRAM rewrites and waiting frees (G11)
    try
    {
        emulator.runGeometry(display_.threeD); // drawn if the main engine's plan gives BG0 to 3D
    }
    catch (const EnginePanic &)
    {
        display_.threeD = ThreeDState{};
    }
    emulator.render(display_, top, bottom);
}
