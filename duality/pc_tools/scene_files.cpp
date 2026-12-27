#include "duality/pc_tools/scene_files.h"

#include "duality/app.h"
#include "duality/asset_pipeline/maps/map_converter.h"
#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/io/scene_data.h"

#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace scene_files {

namespace {

constexpr int CHECK_EVERY = 15;  // frames between checks (~4 per second)
constexpr int NOTICE_FRAMES = 90; // how long "reloaded ..." stays up (~1.5 s)
const std::string SUFFIX = ".scene.json";

struct FileStamp
{
    fs::file_time_type time{};
    uintmax_t size = 0;
    bool operator==(const FileStamp &) const = default;
};

struct SceneFile
{
    fs::path path;
    std::string name;
    bool map = false;     // a Tiled map (.tmj): its scene is made by the map converter
    bool model = false;   // a glTF model (.glb, .gltf): its scene is made by the model converter
    FileStamp stamp;          // as of the last conversion
    FileStamp seen;           // as of the last check
    bool pending = false; // changed; waiting for it to stop changing
    std::vector<uint8_t> bytes;
    SceneData data{};
    std::unique_ptr<scenes::Registrar> registrar; // once it has converted successfully
    std::vector<std::string> errors;
};

std::string folder, mapFolder, modelFolder;
std::deque<SceneFile> files;               // deque: elements never move (the registry points at them)
std::vector<std::vector<uint8_t>> retired; // earlier versions' bytes; see scene_files.h
int frame = 0;
std::string noticeText;
int noticeUntil = 0;

FileStamp stampOf(const fs::path &path)
{
    std::error_code ec; // a file being replaced can briefly be missing: no exception, just no stamp
    FileStamp s;
    s.time = fs::last_write_time(path, ec);
    s.size = fs::file_size(path, ec);
    return s;
}

bool isSceneFile(const fs::path &p)
{
    std::string f = p.filename().string();
    return f.size() > SUFFIX.size() && f.compare(f.size() - SUFFIX.size(), SUFFIX.size(), SUFFIX) == 0;
}

bool isMapFile(const fs::path &p) { return p.extension() == ".tmj"; }
bool isModelFile(const fs::path &p) { return p.extension() == ".glb" || p.extension() == ".gltf"; }

// A scene's source (JSON): the file's text, or the map's or model's scene. Map and model
// problems go to `errors` ("path: error: ...").
std::optional<std::string> sourceOf(const SceneFile &f, std::vector<std::string> *errors = nullptr)
{
    if (f.model) // only its JSON is read: the meshes are compiled in (models.cpp)
    {
        std::vector<std::string> modelErrors, warnings;
        ConvertedModel m;
        if (!convertModelFile(modelFolder, f.path.generic_string(), ModelParts::Names, m, modelErrors, warnings))
        {
            if (errors)
                *errors = modelErrors;
            return std::nullopt;
        }
        return m.sceneJson;
    }
    if (f.map)
    {
        std::vector<MapTileSet> sets;
        std::vector<std::string> mapErrors, warnings;
        ConvertedMap m;
        if (!convertMapFile(mapFolder, f.path.generic_string(), m, sets, mapErrors, warnings, /*withImages=*/false))
        {
            if (errors)
                *errors = mapErrors;
            return std::nullopt;
        }
        return m.sceneJson;
    }
    std::ifstream in(f.path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// Convert a file; on success, swap in the new bytes. Returns whether it succeeded.
bool convert(SceneFile &f)
{
    std::vector<std::string> sceneNames; // Scene properties and instances may name any of them
    for (const SceneFile &other : files)
        sceneNames.push_back(other.name);
    const SceneSource sources = [](const std::string &name) -> std::optional<std::string> {
        for (const SceneFile &other : files)
            if (other.name == name)
                return sourceOf(other);
        return std::nullopt;
    };
    std::vector<std::string> mapErrors;
    std::optional<std::string> text = sourceOf(f, &mapErrors);
    ConvertResult r;
    if (text)
        r = convertScene(*text, sceneNames, {}, {}, {}, {}, sources);
    else if (mapErrors.empty())
        r.errors.push_back("(file): can't read it");

    f.errors.clear();
    for (const std::string &e : mapErrors)
    {
        f.errors.push_back(e);
        std::fprintf(stderr, "%s\n", e.c_str());
    }
    if (!mapErrors.empty())
        return false;
    for (const std::string &e : r.errors)
    {
        f.errors.push_back(f.path.filename().string() + ": " + e);
        std::fprintf(stderr, "%s: error: %s\n", f.path.string().c_str(), e.c_str());
    }
    if (!r.ok())
        return false;

    if (!f.bytes.empty())
        retired.push_back(std::move(f.bytes)); // a running scene may still point into these
    f.bytes = std::move(r.bytes);
    f.data = SceneData{f.name.c_str(), f.bytes.data(), uint32_t(f.bytes.size())};
    if (!f.registrar)
        f.registrar = std::make_unique<scenes::Registrar>(f.data);
    return true;
}

void announce(const std::string &text)
{
    noticeText = text;
    noticeUntil = frame + NOTICE_FRAMES;
    std::printf("%s\n", text.c_str());
    std::fflush(stdout);
}

// After a successful conversion: restart the running scene. If the file was
// another scene, the running one may instance it (ScenePool), and its live
// instances were built from the old version.
void applied(SceneFile &f)
{
    // Each screen's tree (scene_stage.h): the scene it shows, again, on the same screen.
    std::string restarted;
    bool reloaded = false;
    for (int t = 0; t < ENGINE_COUNT; t++)
    {
        SceneTree &tree = app::stage().tree(Engine(t));
        const SceneData *current = tree.currentScene();
        if (!current)
            continue;
        tree.changeScene(*current); // at the end of this frame
        reloaded = reloaded || current == &f.data;
        if (current != &f.data)
            restarted += std::string(restarted.empty() ? "" : ", ") + current->name;
    }
    if (reloaded)
        announce("reloaded " + f.name + (restarted.empty() ? "" : ", restarted " + restarted));
    else if (!restarted.empty())
        announce("updated " + f.name + ", restarted " + restarted);
    else
        announce("updated " + f.name);
}

SceneFile &add(const fs::path &path)
{
    SceneFile &f = files.emplace_back();
    f.path = path;
    f.map = isMapFile(path);
    f.model = isModelFile(path);
    std::string file = path.filename().string();
    f.name = f.map || f.model ? path.stem().string() : file.substr(0, file.size() - SUFFIX.size());
    f.stamp = f.seen = stampOf(path);
    return f;
}

// Every scene again (after one changed: the others may contain it as an instance).
void convertOthers(const SceneFile &changed)
{
    for (SceneFile &f : files)
        if (&f != &changed)
            convert(f);
}

// The files to watch: scene files in the scenes folder, maps in the maps folder, models directly
// in the models folder (one in a subfolder gives meshes, not a scene).
std::vector<fs::path> watched()
{
    std::vector<fs::path> paths;
    std::error_code ec;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder, ec))
        if (isSceneFile(entry.path()))
            paths.push_back(entry.path());
    if (!mapFolder.empty() && fs::is_directory(mapFolder, ec))
        for (const fs::directory_entry &entry : fs::directory_iterator(mapFolder, ec))
            if (isMapFile(entry.path()))
                paths.push_back(entry.path());
    if (!modelFolder.empty() && fs::is_directory(modelFolder, ec))
        for (const fs::directory_entry &entry : fs::directory_iterator(modelFolder, ec))
            if (isModelFile(entry.path()))
                paths.push_back(entry.path());
    return paths;
}

} // namespace

int loadAll(const std::string &dir, const std::string &mapDir, const std::string &modelDir)
{
    // The scenes' default screen plan: project.json's, in the game folder (the current one).
    std::vector<std::string> planErrors;
    if (!loadProjectScreenPlan(".", planErrors))
        for (const std::string &e : planErrors)
            std::fprintf(stderr, "%s\n", e.c_str());
    folder = dir;
    mapFolder = mapDir;
    modelFolder = modelDir;
    if (!fs::is_directory(dir))
    {
        std::fprintf(stderr, "%s: error: no such folder (run from the game's folder, or pass --scenes DIR)\n",
                     dir.c_str());
        return 1;
    }
    int errors = 0;
    // All names first: a scene's Scene properties and instances may name any other scene.
    for (const fs::path &path : watched())
        add(path);
    for (SceneFile &f : files)
    {
        convert(f);
        errors += int(f.errors.size());
    }
    return errors;
}

std::vector<std::string> names()
{
    std::vector<std::string> out;
    for (const SceneFile &f : files)
        if (f.registrar)
            out.push_back(f.name);
    return out;
}

bool hasErrors(const std::string &name)
{
    for (const SceneFile &f : files)
        if (f.name == name)
            return !f.errors.empty();
    return false;
}

void poll()
{
    if (++frame % CHECK_EVERY != 0)
        return;

    for (const fs::path &path : watched())
    {
        SceneFile *f = nullptr;
        for (SceneFile &existing : files)
            if (existing.path == path)
                f = &existing;
        if (!f)
        {
            f = &add(path);
            f->stamp = FileStamp{}; // new: treat as changed
        }

        FileStamp now = stampOf(f->path);
        if (now == f->stamp && !f->pending)
            continue;
        if (!f->pending || now != f->seen)
        {
            f->pending = true; // changed (again): wait until it holds still for one check
            f->seen = now;
            continue;
        }
        f->pending = false;
        f->stamp = now;
        if (convert(*f))
        {
            convertOthers(*f);
            applied(*f);
        }
    }
}

void reloadCurrent()
{
    for (SceneFile &f : files)
        if (app::stage().tree(Engine::Main).currentScene() == &f.data ||
            app::stage().tree(Engine::Sub).currentScene() == &f.data)
        {
            f.stamp = stampOf(f.path);
            if (convert(f))
            {
                convertOthers(f);
                applied(f);
            }
            return;
        }
}

std::vector<std::string> running()
{
    std::vector<std::string> out;
    for (Engine engine : {Engine::Main, Engine::Sub})
        for (const SceneFile &f : files)
            if (app::stage().tree(engine).currentScene() == &f.data)
                out.push_back(f.name);
    return out;
}

std::vector<std::string> errors()
{
    std::vector<std::string> out;
    for (const SceneFile &f : files)
        out.insert(out.end(), f.errors.begin(), f.errors.end());
    return out;
}

std::string notice() { return frame < noticeUntil ? noticeText : std::string(); }

} // namespace scene_files
