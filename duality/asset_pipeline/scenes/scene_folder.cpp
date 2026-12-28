#include "duality/asset_pipeline/scenes/scene_folder.h"

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/fonts/font_converter.h"
#include "duality/asset_pipeline/maps/map_converter.h"
#include "duality/asset_pipeline/models/material_converter.h"
#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/asset_pipeline/models/runtime_models.h"
#include "duality/asset_pipeline/navigation/navigation_baker.h"
#include "duality/asset_pipeline/project/screen_plan_file.h"
#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/scenes/keyframe_converter.h"
#include "duality/asset_pipeline/scenes/scene_budget.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/sound/sound_converter.h"
#include "duality/asset_pipeline/strings/string_table_builder.h"
#include "duality/core/hash.h"
#include "duality/nodes/object/registry.h"
#include "third_party/nlohmann/json.hpp"
#include "duality/core/math/geometry/collision_mesh.h"
#include "duality/render/3d/mesh.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>

namespace {

bool isIdentifier(const std::string &s)
{
    if (s.empty() || !(std::isalpha(uint8_t(s[0])) || s[0] == '_'))
        return false;
    for (char c : s)
        if (!(std::isalnum(uint8_t(c)) || c == '_'))
            return false;
    return true;
}

// Each AnimationPlayer's `library` names a model or an animations/LIBRARY.anim.json file (`libraries`):
// otherwise play() stops the game. Only the file's own nodes; an instance's scene is checked itself.
void checkLibraries(const std::string &where, const std::string &text, const std::set<std::string> &libraries,
                    std::vector<std::string> &errors)
{
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false, true);
    const TypeInfo *player = registry::find("AnimationPlayer");
    if (!player || !doc.is_object() || !doc.contains("nodes") || !doc["nodes"].is_array())
        return;
    for (const nlohmann::json &n : doc["nodes"])
    {
        if (!n.is_object() || !n.contains("type") || !n["type"].is_string() || !n.contains("props") ||
            !n["props"].is_object() || !n["props"].contains("library") || !n["props"]["library"].is_string())
            continue;
        const TypeInfo *type = registry::find(n["type"].get<std::string>().c_str());
        const std::string library = n["props"]["library"].get<std::string>();
        if (!type || !type->inherits(*player) || library.empty() || libraries.count(library))
            continue;
        const std::string name = n.contains("name") && n["name"].is_string() ? n["name"].get<std::string>() : "?";
        errors.push_back(where + ": error: AnimationPlayer '" + name + "': library '" + library +
                         "' is neither a model (models/" + library + ".glb) nor an animation file (animations/" +
                         library + ".anim.json)");
    }
}

// Whether a scene file's own screen plan has a Camera layer. (The converter reports a plan it can't read.)
bool planHasCamera(const std::string &text)
{
    const nlohmann::ordered_json doc = nlohmann::ordered_json::parse(text, nullptr, false, true);
    ScreenPlanSpec plan;
    std::string ignored;
    return doc.is_object() && doc.contains("screenPlan") && parseScreenPlan(doc["screenPlan"], plan, ignored) &&
           toScreenPlan(plan).layerWith(LayerRole::Camera) >= 0;
}

// Whether one of the file's own nodes is of type `typeName` or a type derived from it.
bool hasNodeOfType(const std::string &text, const char *typeName)
{
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false, true);
    const TypeInfo *wanted = registry::find(typeName);
    if (!wanted || !doc.is_object() || !doc.contains("nodes") || !doc["nodes"].is_array())
        return false;
    for (const nlohmann::json &n : doc["nodes"])
    {
        if (!n.is_object() || !n.contains("type") || !n["type"].is_string())
            continue;
        const TypeInfo *type = registry::find(n["type"].get<std::string>().c_str());
        if (type && type->inherits(*wanted))
            return true;
    }
    return false;
}

// The scene's binary as a C array and its DL_SCENE line.
std::string sceneToCpp(const std::string &source, const std::string &name, const std::vector<uint8_t> &bytes)
{
    std::string cpp = "\n// " + source + " (" + std::to_string(bytes.size()) + " bytes)\n";
    cpp += "static const uint8_t " + name + "_bytes[] = {";
    for (size_t i = 0; i < bytes.size(); i++)
    {
        char hex[8];
        std::snprintf(hex, sizeof hex, "0x%02x,", bytes[i]);
        cpp += (i % 16 == 0 ? "\n    " : " ") + std::string(hex);
    }
    return cpp + "\n};\nDL_SCENE(" + name + ", " + name + "_bytes);\n";
}

// START_SCENE (or the only scene) and START_SCENE_OTHER must name scenes that converted. A game
// with no scenes yet (a new one, before the editor makes its first) builds with no start scene:
// app::run then shows empty screens.
void checkStartScenes(const std::vector<std::string> &names, std::string &start, const std::string &startOther,
                      std::vector<std::string> &errors)
{
    if (start.empty() && names.size() == 1)
        start = names[0];
    const auto known = [&](const std::string &n) { return std::find(names.begin(), names.end(), n) != names.end(); };
    if (start.empty() && names.empty())
        ;
    else if (start.empty())
        errors.push_back("dlscene: error: several scenes; set START_SCENE in the Makefile (or: build START_SCENE=name)");
    else if (!known(start))
    {
        std::string list;
        for (const std::string &n : names)
            list += " " + n;
        errors.push_back("dlscene: error: START_SCENE '" + start + "' is not a scene (scenes:" + list + ")");
    }
    if (!startOther.empty() && !known(startOther))
        errors.push_back("dlscene: error: START_SCENE_OTHER '" + startOther + "' is not a scene");
}

} // namespace

std::string sceneName(const std::string &path)
{
    size_t slash = path.find_last_of("/\\");
    std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const std::string suffix = ".scene.json";
    if (file.size() > suffix.size() && file.compare(file.size() - suffix.size(), suffix.size(), suffix) == 0)
        return file.substr(0, file.size() - suffix.size());
    return "";
}

GeneratedCpp makeScenesCpp(const SceneRunInputs &in, std::string &fontsCpp)
{
    GeneratedCpp out;
    std::vector<std::string> &errors = out.errors;

    // The models' names, materials, textures' names and scenes (only the glTF's JSON is read):
    // scenes name their meshes and instance their scenes, material files may name their
    // textures or replace their materials. The model run reports their problems.
    std::vector<std::string> modelProblems, modelWarnings;
    const std::vector<ConvertedModel> models =
        in.modelRoot.empty() ? std::vector<ConvertedModel>{}
                             : convertModelFolder(in.modelRoot, ModelParts::Names, modelProblems, modelWarnings);
    // Their meshes' and textures' sizes, for the budgets, from the model run (encoding the textures again
    // would double the build's longest run).
    AssetCosts modelCosts;
    if (!in.modelCosts.empty())
    {
        std::string text;
        if (!readTextFile(in.modelCosts, text) || !parseAssetCosts(text, modelCosts))
            out.warnings.push_back(in.modelCosts + ": warning: can't read the model run's costs; the scenes' "
                                                   "budgets leave the models out");
    }
    std::vector<std::unique_ptr<MeshEntry>> modelMeshes; // names only: enough to check scenes
    std::list<Mesh> modelMeshData;
    for (const ConvertedModel &m : models)
        for (const std::string &name : m.meshNames)
        {
            const Mesh &mesh = modelMeshData.emplace_back(
                Mesh{name.c_str(), core::hashName(name.c_str()), nullptr, 0, 0, 0, 0, AABB{}});
            modelMeshes.push_back(std::make_unique<MeshEntry>(mesh));
        }
    std::vector<std::unique_ptr<CollisionMeshEntry>> collisionMeshes; // also names only ("level/Ground")
    std::list<CollisionMesh> collisionMeshData;
    for (const ConvertedModel &m : models)
        for (const std::string &name : m.collisionMeshNames)
        {
            CollisionMesh &mesh = collisionMeshData.emplace_back();
            mesh.name = name.c_str();
            mesh.id = core::hashName(name.c_str());
            collisionMeshes.push_back(std::make_unique<CollisionMeshEntry>(mesh));
        }

    // What an AnimationPlayer's library may name: a model, or a keyframe animation file.
    std::set<std::string> libraries;
    for (const ConvertedModel &m : models)
        libraries.insert(m.name);
    for (const std::string &file : findKeyframeFiles(in.keyframeRoot))
        libraries.insert(keyframeLibraryName(in.keyframeRoot, file));

    // The game's imported textures and sounds, by name: scenes may name them.
    std::vector<std::string> artNames, soundNames;
    if (!in.artRoot.empty())
        for (const std::string &file : findArtFiles(in.artRoot))
            artNames.push_back(artName(in.artRoot, file));
    if (!in.soundRoot.empty())
        for (const SoundFile &f : findSoundFiles(in.soundRoot))
            soundNames.push_back(f.name);

    // Materials (the files', then the models' own where no file replaces them), registered while
    // this runs so the scenes can name them.
    RuntimeMaterials materials;
    materials.load(in.materialRoot, materialTextureNames(in.artRoot, models), errors);
    for (const ConvertedModel &m : models)
        for (const ConvertedMaterial &c : m.materials)
            if (!StandardMaterial3D::find(c.name.c_str()))
                materials.add(c);

    // The string keys: a Label's text may be one (strings.csv's own problems are the strings run's).
    {
        std::vector<std::string> ignored;
        setStringKeys(in.stringsFile.empty() ? std::vector<std::string>{} : stringTableKeys(in.stringsFile, ignored));
    }

    // Fonts first: scenes name them.
    std::vector<std::string> fontNames;
    GeneratedCpp fonts = makeFontsCpp(in.fontFiles, fontNames);
    errors.insert(errors.end(), fonts.errors.begin(), fonts.errors.end());
    fontsCpp = std::move(fonts.cpp);

    // Every scene's name, so Scene properties ("fruitScene": "fruit") can be checked;
    // the maps are scenes too, and their layers' names. Every scene's source, for
    // instances (docs/learning/scenes.html, section 8): the files, and the maps' scenes.
    std::vector<std::string> allNames, mapLayers;
    std::map<std::string, std::string> sourceFiles;        // scene name -> file
    std::vector<std::pair<std::string, std::string>> maps; // map name -> its scene (JSON)
    for (const std::string &file : in.sceneFiles)
    {
        allNames.push_back(sceneName(file));
        sourceFiles[sceneName(file)] = file;
    }
    if (!in.mapRoot.empty())
    {
        std::vector<std::string> mapErrors; // the map run reports them
        maps = mapScenes(in.mapRoot);
        for (const auto &[name, json] : maps)
        {
            if (sourceFiles.count(name))
                errors.push_back(in.mapRoot + ": error: map '" + name + "' and scene file '" + sourceFiles[name] +
                                 "' have the same name");
            allNames.push_back(name);
        }
        mapLayers = mapLayerNames(in.mapRoot, mapErrors);
    }
    // The models' scenes (model_converter.h): a model directly in the folder, named like a scene
    // file, is a scene of that name; one in a subfolder gives only its meshes.
    std::vector<const ConvertedModel *> modelScenes;
    for (const ConvertedModel &m : models)
    {
        if (!isIdentifier(m.name))
            continue;
        const bool clash = sourceFiles.count(m.name) ||
                           std::any_of(maps.begin(), maps.end(), [&](const auto &map) { return map.first == m.name; });
        if (clash)
        {
            errors.push_back(m.source + ": error: a scene or map named '" + m.name + "' exists already");
            continue;
        }
        modelScenes.push_back(&m);
        allNames.push_back(m.name);
    }
    const SceneSource sources = [&](const std::string &name) -> std::optional<std::string> {
        auto file = sourceFiles.find(name);
        std::string text;
        if (file != sourceFiles.end() && readTextFile(file->second, text))
            return text;
        for (const auto &[mapScene, json] : maps)
            if (mapScene == name)
                return json;
        for (const ConvertedModel *m : modelScenes)
            if (m->name == name)
                return m->sceneJson;
        return std::nullopt;
    };

    // The scene files, then the maps' and the models' scenes.
    out.cpp = "// Generated by dlscene from the scene files. Do not edit; edit the .scene.json files.\n\n"
              "#include \"duality/nodes/io/scene_data.h\"\n\n#include <cstdint>\n";
    std::vector<std::pair<std::string, std::string>> toConvert; // (where, scene name)
    for (const std::string &file : in.sceneFiles)
        toConvert.push_back({file, sceneName(file)});
    for (const auto &[name, json] : maps)
        toConvert.push_back({in.mapRoot + "/" + name + ".tmj", name});
    for (const ConvertedModel *m : modelScenes)
        toConvert.push_back({m->source, m->name});
    std::vector<std::string> converted;
    std::optional<SceneBudgetBook> budgetBook; // read when the first scene file converts
    // Scenes with a NavigationRegion3D (or an instance of one that has) are loaded and baked
    // (navigation_baker.h), against the models' collision meshes with their triangles.
    std::map<std::string, bool> mentions;
    std::function<bool(const std::string &)> hasRegion = [&](const std::string &name) {
        auto known = mentions.find(name);
        if (known != mentions.end())
            return known->second;
        mentions[name] = false; // a scene can't contain itself; the converter reports it
        const std::optional<std::string> text = sources(name);
        bool found = text && text->find("\"NavigationRegion3D\"") != std::string::npos;
        static const std::regex instance("\"instance\"\\s*:\\s*\"([A-Za-z0-9_]+)\"");
        if (text && !found)
            for (std::sregex_iterator i(text->begin(), text->end(), instance), end; i != end && !found; ++i)
                found = hasRegion((*i)[1].str());
        return mentions[name] = found;
    };
    std::unique_ptr<RuntimeModels> collisionModels; // loaded for the first scene with a region
    std::string navigationCpp;
    int bakes = 0;
    bool localPlay = false;
    bool cameras = projectScreenPlan().layerWith(LayerRole::Camera) >= 0;
    for (const auto &[where, name] : toConvert)
    {
        if (!isIdentifier(name))
        {
            errors.push_back(where + ": error: scene files are named NAME.scene.json, NAME being letters, digits and _");
            continue;
        }
        std::optional<std::string> text = sources(name);
        if (!text)
        {
            errors.push_back(where + ": error: can't read the file");
            continue;
        }
        ConvertResult r = convertScene(*text, allNames, fontNames, artNames, soundNames, mapLayers, sources);
        for (const std::string &e : r.errors)
            errors.push_back(where + ": error: " + e);
        if (!r.ok())
            continue;
        converted.push_back(name);
        out.cpp += sceneToCpp(where, name, r.bytes);
        if (sourceFiles.count(name))
        {
            checkLibraries(where, *text, libraries, errors);
            localPlay = localPlay || hasNodeOfType(*text, "LocalSession");
            cameras = cameras || planHasCamera(*text);
        }
        if (sourceFiles.count(name)) // a map's or a model's scene: counted where a scene file instances it
        {
            if (!budgetBook)
                budgetBook = loadSceneBudgetBook(in.artRoot, modelCosts, models, in.materialRoot, in.effectRoot);
            const SceneBudget budget = sceneBudget(*text, sources, *budgetBook, projectVramRecipe());
            for (const std::string &e : budget.errors)
                errors.push_back(where + ": error: " + e);
            for (const std::string &w : budget.warnings)
                out.warnings.push_back(where + ": warning: " + w);
            if (budget.threeD())
                out.report.push_back(sceneBudgetLine(where, budget));
        }
        if (!hasRegion(name))
            continue;
        if (!collisionModels && !in.modelRoot.empty())
        {
            collisionModels = std::make_unique<RuntimeModels>();
            std::vector<std::string> ignored, ignoredWarnings; // the model run reports them
            collisionModels->load(in.modelRoot, ModelParts::Meshes, ignored, ignoredWarnings);
        }
        std::vector<std::string> bakeErrors;
        for (const BakedNavigation &b : bakeSceneNavigation(name, r.bytes, bakeErrors))
        {
            navigationCpp += "\n" + navigationBakeToCpp(b, std::to_string(bakes++));
            char line[200];
            std::snprintf(line, sizeof line, "navigation %s: %dx%d cells, %d walkable, %d flyable, baked in %.0f ms",
                          b.name.c_str(), b.width, b.height, b.walkable, b.flyable, b.millis);
            out.report.push_back(line);
        }
        for (const std::string &e : bakeErrors)
            errors.push_back(where + ": error: " + e);
    }
    if (!navigationCpp.empty())
        out.cpp += "\n#include \"duality/core/navigation/navigation_bake.h\"\n\nnamespace {\n" + navigationCpp +
                   "} // namespace\n";

    std::string start = in.start;
    if (errors.empty())
        checkStartScenes(converted, start, in.startOther, errors);
    if (!errors.empty())
    {
        out.cpp.clear();
        return out;
    }
    out.cpp += "\n// The scene the game starts in (START_SCENE); read by the engine's main().\n";
    out.cpp += "extern const char *const dlStartScene = \"" + start + "\";\n";
    out.cpp += "// A one-screen scene on the other screen at start (START_SCENE_OTHER; \"\": none).\n";
    out.cpp += "extern const char *const dlStartSceneOther = \"" + in.startOther + "\";\n";
    out.cpp += "// Idle frames from the start (project.json's lowProcessorMode; nodes/tree/idle_frames.h).\n";
    out.cpp += std::string("extern const bool dlLowProcessorMode = ") + (in.lowProcessorMode ? "true" : "false") + ";\n";
    out.cpp += "// A screen plan has a Camera layer: main() reserves the pictures' memory (render/textures/live_camera.h).\n";
    out.cpp += std::string("extern const bool dlUsesCameras = ") + (cameras ? "true" : "false") + ";\n";
    // Only these lines name the wireless code, so the linker leaves it out of every other game.
    if (localPlay)
        out.cpp += "// A scene has a LocalSession: this game plays over local wireless.\n"
                   "#include \"duality/nodes/lockstep/local_session.h\"\n#include \"duality/platform/platform.h\"\n"
                   "void dlStartLocalPlay() { LocalSession::useLink(consoleLocalLink(), platform::gameName); }\n";
    else
        out.cpp += "// No scene has a LocalSession: no local wireless.\nvoid dlStartLocalPlay() {}\n";
    return out;
}
