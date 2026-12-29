// Tests for a scene's preview around the game's first build (editor/canvas/preview/preview_scene.h,
// editor/project/node_types/project_assets.h): no complaints about types nobody knows yet, and the textures the
// game's code draws once they are known.

#include "editor/canvas/preview/preview_platform.h"
#include "editor/canvas/preview/preview_scene.h"
#include "editor/project/node_types/project_assets.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

namespace {

constexpr char SCENE[] = R"json({ "nodes": [
    { "name": "level", "type": "Node2D" },
    { "name": "walker", "type": "FirstBuildWalker", "parent": "." },
    { "name": "blade", "type": "Sprite2D", "parent": ".", "props": { "texture": "first_build_blade" } } ],
  "connections": [ { "from": "walker", "signal": "died", "to": "walker", "method": "onDied" } ] })json";

constexpr char REGISTRY[] = R"json({ "types": [
    { "name": "FirstBuildWalker", "base": "Node2D", "properties": [], "signals": [ { "name": "died", "args": "()" } ],
      "methods": [ { "name": "onDied", "args": "()" } ] } ],
  "textures": [ { "name": "first_build_blade", "width": 32, "height": 32 } ] })json";

std::vector<std::string> problemsOf(const std::string &scene, const ProjectAssets &assets)
{
    std::vector<std::string> problems;
    PreviewScene preview;
    preview.rebuild("level", scene, assets, {"level"}, [](const std::string &) { return std::optional<std::string>(); },
                    problems);
    return problems;
}

} // namespace

// The editor's platform layer has the canvas's display; the tests have a platform of their own (host_platform.cpp),
// and nothing here draws.
DisplayEmulator &preview_platform::display()
{
    static DisplayEmulator emulator;
    return emulator;
}

TEST(preview_scene_waits_for_the_games_types_before_complaining)
{
    const std::filesystem::path game = std::filesystem::temp_directory_path() / "duality_first_build_test";
    std::filesystem::remove_all(game);
    std::filesystem::create_directories(game / "build");
    std::ofstream(game / "build/docs.json") << "{}";
    std::vector<std::string> messages;
    ProjectAssets assets;
    assets.load(game.generic_string(), ".", messages);
    CHECK(!assets.hasGameTypes() && problemsOf(SCENE, assets).empty());
    CHECK(!problemsOf("{ \"nodes\": [ ", assets).empty()); // not a scene: said at once

    // The first build ends: the types are read again, the assets stay.
    std::ofstream(game / "build/registry.json") << REGISTRY;
    assets.loadTypes(game.generic_string(), ".", messages);
    CHECK(assets.hasGameTypes() && problemsOf(SCENE, assets).size() == 1); // the texture game code draws
    assets.addPlaceholders(messages);
    CHECK(problemsOf(SCENE, assets).empty());

    std::string wrong = SCENE;
    wrong.replace(wrong.find("onDied"), 6, "onGone");
    CHECK(problemsOf(wrong, assets).size() == 1); // and now a real mistake is reported
    std::filesystem::remove_all(game);
}
