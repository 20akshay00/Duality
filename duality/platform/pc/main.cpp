// The PC host's entry point.
//
//   node_tree.exe [--scene NAME] [--scenes DIR]
//
// Unlike the DS, the PC reads the scene files themselves (no dlscene step): it
// converts every DIR/*.scene.json (default: scenes/) with the same converter
// code, registers the results like DL_SCENE does, and starts in --scene, or
// the Makefile's START_SCENE, or the only scene there is.

#include "duality/app.h"
#include "duality/core/assert.h"
#include "duality/scene/scene_data.h"
#include "duality/tools/scene_converter.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> // lets SDL adapt main() where a platform needs it

#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

extern const char *const dlStartScene; // build/pc/start_scene.cpp: START_SCENE ("" if unset)

namespace {

// One scene read from a file. The bytes must stay put: loaded nodes point into them.
struct SceneFile
{
    std::string name;
    std::vector<uint8_t> bytes;
    SceneData data{};
    std::unique_ptr<scenes::Registrar> registrar;
};

std::deque<SceneFile> sceneFiles; // deque: elements never move when more are added

int loadSceneFiles(const std::filesystem::path &dir)
{
    namespace fs = std::filesystem;
    const std::string suffix = ".scene.json";
    int errors = 0;
    if (!fs::is_directory(dir))
    {
        std::fprintf(stderr, "%s: error: no such folder (run from the game's folder, or pass --scenes DIR)\n",
                     dir.string().c_str());
        return 1;
    }
    for (const fs::directory_entry &entry : fs::directory_iterator(dir))
    {
        std::string file = entry.path().filename().string();
        if (file.size() <= suffix.size() || file.compare(file.size() - suffix.size(), suffix.size(), suffix) != 0)
            continue;
        std::ifstream in(entry.path(), std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();

        ConvertResult r = convertScene(text.str());
        for (const std::string &e : r.errors)
            std::fprintf(stderr, "%s: error: %s\n", entry.path().string().c_str(), e.c_str());
        errors += int(r.errors.size());
        if (!r.ok())
            continue;

        SceneFile &s = sceneFiles.emplace_back();
        s.name = file.substr(0, file.size() - suffix.size());
        s.bytes = std::move(r.bytes);
        s.data = SceneData{s.name.c_str(), s.bytes.data(), uint32_t(s.bytes.size())};
        s.registrar = std::make_unique<scenes::Registrar>(s.data);
    }
    return errors;
}

[[noreturn]] void fail(const std::string &message)
{
    std::fprintf(stderr, "%s\n", message.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "duality", message.c_str(), nullptr);
    std::exit(1);
}

} // namespace

int main(int argc, char **argv)
{
    std::string start = dlStartScene, dir = "scenes";
    for (int i = 1; i < argc; i++)
    {
        if (std::strcmp(argv[i], "--scene") == 0 && i + 1 < argc)
            start = argv[++i];
        else if (std::strcmp(argv[i], "--scenes") == 0 && i + 1 < argc)
            dir = argv[++i];
        else
            fail(std::string("unknown argument '") + argv[i] + "'\nusage: [--scene NAME] [--scenes DIR]");
    }

    int errors = loadSceneFiles(dir);
    if (errors)
        fail(std::to_string(errors) + " error(s) in the scene files (listed in the console)");
    if (start.empty() && sceneFiles.size() == 1)
        start = sceneFiles.front().name;
    if (!scenes::find(start.c_str()))
    {
        std::string list;
        for (const SceneFile &s : sceneFiles)
            list += " " + s.name;
        fail(start.empty() ? "several scenes: choose one with --scene NAME (scenes:" + list + ")"
                           : "no scene '" + start + "' (scenes:" + list + ")");
    }
    app::run(start.c_str());
}
