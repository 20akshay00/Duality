// The scene run (scene_folder.h): the checks across a game's scene files that no single scene's
// conversion can make, such as which scene the game starts in.

#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/asset_pipeline/project/asset_costs.h"
#include "duality/asset_pipeline/project/input_converter.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/scenes/scene_folder.h"
#include "duality/core/hash.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

// A folder of minimal scene files, one per name.
std::vector<std::string> sceneFiles(const std::string &folder, const std::vector<std::string> &fileNames)
{
    const fs::path dir = fs::temp_directory_path() / folder;
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::vector<std::string> paths;
    for (const std::string &name : fileNames)
    {
        const fs::path p = dir / name;
        std::ofstream(p, std::ios::binary) << R"({ "nodes": [ { "name": "Root", "type": "Node" } ] })";
        paths.push_back(p.generic_string());
    }
    return paths;
}

bool hasError(const GeneratedCpp &run, const std::string &part)
{
    for (const std::string &e : run.errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

} // namespace

TEST(scene_run_starts_in_the_only_scene)
{
    SceneRunInputs in;
    in.sceneFiles = sceneFiles("duality_scene_run_one", {"level1.scene.json"});
    std::string fontsCpp;
    const GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok());
    CHECK(run.cpp.find("DL_SCENE(level1, level1_bytes);") != std::string::npos);
    CHECK(run.cpp.find("dlStartScene = \"level1\"") != std::string::npos);
    CHECK(run.cpp.find("dlStartSceneOther = \"\"") != std::string::npos);
}

TEST(scene_run_without_scenes_has_no_start_scene)
{
    SceneRunInputs in; // a new game: no scene files yet
    std::string fontsCpp;
    GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok());
    CHECK(run.cpp.find("dlStartScene = \"\"") != std::string::npos);

    in.start = "main"; // a start scene named but not made is still an error
    run = makeScenesCpp(in, fontsCpp);
    CHECK(hasError(run, "START_SCENE 'main' is not a scene"));
}

TEST(scene_run_needs_a_start_scene_among_several)
{
    SceneRunInputs in;
    in.sceneFiles = sceneFiles("duality_scene_run_two", {"a.scene.json", "b.scene.json"});
    std::string fontsCpp;
    GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(hasError(run, "several scenes; set START_SCENE"));
    CHECK(run.cpp.empty()); // nothing to write when the build fails

    in.start = "c";
    run = makeScenesCpp(in, fontsCpp);
    CHECK(hasError(run, "START_SCENE 'c' is not a scene (scenes: a b)"));

    in.start = "b";
    in.startOther = "d";
    run = makeScenesCpp(in, fontsCpp);
    CHECK(run.errors.size() == 1 && hasError(run, "START_SCENE_OTHER 'd' is not a scene"));

    in.startOther = "a";
    run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok() && run.cpp.find("dlStartSceneOther = \"a\"") != std::string::npos);
    CHECK(run.cpp.find("dlLowProcessorMode = false;") != std::string::npos);
    in.lowProcessorMode = true;
    run = makeScenesCpp(in, fontsCpp);
    CHECK(run.cpp.find("dlLowProcessorMode = true;") != std::string::npos);
}

TEST(scene_run_reserves_camera_memory_only_for_a_camera_layer)
{
    SceneRunInputs in;
    in.sceneFiles = sceneFiles("duality_scene_run_camera", {"game.scene.json", "photo.scene.json"});
    in.start = "game";
    std::string fontsCpp;
    GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok() && run.cpp.find("dlUsesCameras = false;") != std::string::npos);

    // One scene's own plan is enough; the live picture is a texture scene files may name.
    std::ofstream(in.sceneFiles[1], std::ios::binary)
        << R"({ "screenPlan": { "BG0": "Off", "BG1": "Off", "BG2": "Off", "BG3": "Camera Live" },
                "nodes": [ { "name": "Root", "type": "Background2D",
                             "props": { "texture": "camera/live", "layer": "Live" } } ] })";
    run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok() && run.cpp.find("dlUsesCameras = true;") != std::string::npos);

    // Or the project's.
    in.sceneFiles.pop_back();
    const ScreenPlan before = projectScreenPlan();
    ScreenPlan plan;
    plan.roles[1] = plan.roles[2] = LayerRole::Off;
    plan.roles[3] = LayerRole::Camera;
    plan.names[3] = core::hashName("Live");
    setProjectScreenPlan(plan);
    run = makeScenesCpp(in, fontsCpp);
    setProjectScreenPlan(before);
    CHECK(run.ok() && run.cpp.find("dlUsesCameras = true;") != std::string::npos);
}

TEST(scene_run_links_local_wireless_only_for_a_scene_with_a_session)
{
    SceneRunInputs in;
    in.sceneFiles = sceneFiles("duality_scene_run_wireless", {"game.scene.json", "lobby.scene.json"});
    in.start = "game";
    std::string fontsCpp;
    GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok() && run.cpp.find("void dlStartLocalPlay() {}") != std::string::npos);
    CHECK(run.cpp.find("consoleLocalLink") == std::string::npos); // naming it would link the radio

    std::ofstream(in.sceneFiles[1], std::ios::binary)
        << R"({ "nodes": [ { "name": "Root", "type": "Node" }, { "name": "S", "type": "LocalSession", "parent": "." } ] })";
    run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok() && run.cpp.find("LocalSession::useLink(consoleLocalLink()") != std::string::npos);
}

TEST(scene_run_rejects_a_file_name_that_is_no_identifier)
{
    SceneRunInputs in;
    in.sceneFiles = sceneFiles("duality_scene_run_names", {"level1.scene.json", "my level.scene.json"});
    in.start = "level1";
    std::string fontsCpp;
    const GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(run.errors.size() == 1 && hasError(run, "my level.scene.json: error: scene files are named NAME.scene.json"));
}

TEST(scene_run_knows_the_models_collision_meshes)
{
    // examples/features_3d/models/level.glb has a "Ground-col" node: its model scene names the collision mesh
    // "level/Ground", which the run must know though it reads only the models' JSON.
    SceneRunInputs in;
    in.sceneFiles = sceneFiles("duality_scene_run_collision", {"walk.scene.json"});
    in.artRoot = "examples/features_3d/art";
    in.materialRoot = "examples/features_3d/materials";
    in.modelRoot = "examples/features_3d/models";
    in.start = "walk"; // the models' scenes are scenes too
    std::string fontsCpp;
    const GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(!hasError(run, "collision mesh"));
    CHECK(run.ok());
}

TEST(scene_run_budgets_models_from_the_model_runs_costs)
{
    // A scene instancing examples/features_3d's level model. The scene run reads only the models' JSON, so its
    // polygons come from the costs the model run writes beside models.cpp (asset_costs.h).
    const fs::path dir = fs::temp_directory_path() / "duality_scene_run_costs";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "walk.scene.json", std::ios::binary)
        << R"({ "nodes": [ { "name": "Root", "type": "Node3D" },
               { "name": "Level", "parent": ".", "instance": "level" } ] })";
    SceneRunInputs in;
    in.sceneFiles = {(dir / "walk.scene.json").generic_string()};
    in.artRoot = "examples/features_3d/art";
    in.materialRoot = "examples/features_3d/materials";
    in.modelRoot = "examples/features_3d/models";
    in.start = "walk";
    std::string fontsCpp;
    auto reportLine = [](const GeneratedCpp &run) {
        for (const std::string &line : run.report)
            if (line.find("walk.scene.json") != std::string::npos)
                return line;
        return std::string();
    };

    // No costs: the level's meshes and textures aren't counted.
    in.modelCosts = (dir / "missing.costs.json").generic_string();
    GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok() && reportLine(run).empty());
    CHECK(!run.warnings.empty() && run.warnings[0].find("can't read the model run's costs") != std::string::npos);

    // The model run's costs: the level is counted.
    std::vector<std::string> errors, warnings;
    const AssetCosts costs = modelCosts(convertModelFolder(in.modelRoot, ModelParts::All, errors, warnings));
    CHECK(!costs.meshes.empty());
    in.modelCosts = assetCostsPath((dir / "models.cpp").generic_string());
    CHECK(in.modelCosts == (dir / "models.costs.json").generic_string());
    std::ofstream(in.modelCosts, std::ios::binary) << assetCostsJson(costs);
    run = makeScenesCpp(in, fontsCpp);
    CHECK(run.ok() && run.warnings.empty());
    CHECK(reportLine(run).find("at most ") != std::string::npos);

    // The file reads back as it was written.
    AssetCosts back;
    CHECK(parseAssetCosts(assetCostsJson(costs), back));
    CHECK(back.textures == costs.textures && back.meshes == costs.meshes);
    CHECK(!parseAssetCosts("{ \"meshes\": { \"m\": 3 } }", back));
}

TEST(input_run_without_a_file_binds_nothing)
{
    const GeneratedCpp run = makeInputCpp("");
    CHECK(run.ok() && run.cpp == emptyInputMap());
    CHECK(makeInputCpp("no_such_folder/input.json").cpp == emptyInputMap());
}

TEST(scene_run_checks_an_animation_players_library)
{
    const fs::path dir = fs::temp_directory_path() / "duality_scene_run_library";
    fs::remove_all(dir);
    fs::create_directories(dir / "animations");
    std::ofstream(dir / "animations" / "intro.anim.json", std::ios::binary)
        << R"({ "animations": [ { "name": "Open", "length": 1, "tracks": [] } ] })";
    std::ofstream(dir / "title.scene.json", std::ios::binary) << R"({ "nodes": [
        { "name": "Root", "type": "Node2D" },
        { "name": "Intro", "type": "AnimationPlayer", "parent": ".", "props": { "library": "intro" } },
        { "name": "Typo", "type": "AnimationPlayer", "parent": ".", "props": { "library": "intor" } } ] })";
    SceneRunInputs in;
    in.sceneFiles = {(dir / "title.scene.json").generic_string()};
    in.keyframeRoot = (dir / "animations").generic_string();
    std::string fontsCpp;
    const GeneratedCpp run = makeScenesCpp(in, fontsCpp);
    CHECK(run.errors.size() == 1);
    CHECK(hasError(run, "AnimationPlayer 'Typo': library 'intor' is neither a model"));
}
