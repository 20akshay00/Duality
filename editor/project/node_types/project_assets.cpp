#include "editor/project/node_types/project_assets.h"

#include "duality/asset_pipeline/art/texture_3d_converter.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/nodes/object/registry.h"
#include "duality/asset_pipeline/source_code/doc_extractor.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/sound/sound_converter.h"

#include "third_party/nlohmann/json.hpp"

#include <fstream>
#include <sstream>

namespace {

bool readText(const std::string &path, std::string &out)
{
    std::ifstream in(utf8Path(path), std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    out = text.str();
    return bool(in);
}

} // namespace

void ProjectAssets::clear()
{
    models_.reset(); // its materials name its textures
    maps_.reset(); // before the art and fonts: nothing else refers to them, but keep the order tidy
    materials_.clear();
    placeholders_.clear();
    art_.clear();
    artMessages_.clear();
    fonts_.clear();
    soundNames_.clear();
    gameTypes_ = GameTypeTable();
    catalog_ = TypeCatalog();
    hasGameTypes_ = false;
}

std::vector<std::pair<std::string, std::pair<int, int>>>
ProjectAssets::readTypes(const std::string &projectFolder, const std::string &engineFolder,
                         std::vector<std::string> &messages)
{
    gameTypes_ = GameTypeTable();
    catalog_ = TypeCatalog();
    hasGameTypes_ = false;
    std::string registry;
    std::vector<std::pair<std::string, std::pair<int, int>>> gameTextures;
    if (readText(projectFolder + "/build/registry.json", registry))
    {
        std::string error;
        hasGameTypes_ = gameTypes_.read(registry, error);
        if (!hasGameTypes_)
            messages.push_back("build/registry.json: " + error);
        const nlohmann::json j = nlohmann::json::parse(registry, nullptr, false, true);
        if (j.is_object() && j.contains("textures") && j["textures"].is_array())
            for (const auto &t : j["textures"])
                if (t.is_object() && t.value("name", "") != "")
                    gameTextures.push_back({t["name"], {t.value("width", 0), t.value("height", 0)}});
    }
    else
        messages.push_back("no build/registry.json yet: build the game once so the editor knows its node types "
                           "(until then they show as plain nodes)");

    // The catalog: the game's registry and docs, or without a build the engine's own types
    // without docs (reading them needs dldoc's C++ parser; the build the editor starts for a
    // missing registry writes docs.json too).
    std::string docs;
    if (!readText(projectFolder + "/build/docs.json", docs))
    {
        std::vector<std::string> ignored;
        docs = docsJson(extractDocs(findSourceFiles(engineFolder + "/duality"), {}, ignored));
    }
    std::string catalogError;
    if (!catalog_.load(hasGameTypes_ ? registry : registryJson(), docs, catalogError))
        messages.push_back("build/registry.json: " + catalogError);
    catalog_.markGameTypes([](const std::string &name) { return registry::find(name.c_str()) != nullptr; });

    return gameTextures;
}

void ProjectAssets::loadTypes(const std::string &projectFolder, const std::string &engineFolder,
                              std::vector<std::string> &messages)
{
    readTypes(projectFolder, engineFolder, messages);
}

void ProjectAssets::load(const std::string &projectFolder, const std::string &engineFolder,
                         std::vector<std::string> &messages)
{
    clear();
    std::vector<std::string> warnings;
    // The build's cache of 3D texture encodings (duality.mk's TEXTURE_CACHE): without it the models'
    // Compressed4x4 textures are encoded again on every open, about 36 s for examples/wizard.
    setTexture3DCacheFolder(projectFolder + "/build/texture_cache");

    // The game's node types, and the textures its code draws (for placeholders).
    const std::vector<std::pair<std::string, std::pair<int, int>>> gameTextures =
        readTypes(projectFolder, engineFolder, messages);

    fonts_ = loadFontFolders({engineFolder + "/fonts", projectFolder + "/fonts"}, messages);
    const size_t messagesBefore = messages.size(), warningsBefore = warnings.size();
    art_ = loadArtFolder(projectFolder + "/art", messages, warnings);
    artMessages_.assign(messages.begin() + long(messagesBefore), messages.end());
    artMessages_.insert(artMessages_.end(), warnings.begin() + long(warningsBefore), warnings.end());
    maps_ = std::make_unique<RuntimeMaps>();
    maps_->load(projectFolder + "/maps", messages, warnings);
    materials_.load(projectFolder + "/materials", {}, messages); // texture names checked by the build
    models_ = std::make_unique<RuntimeModels>();
    models_->load(projectFolder + "/models", ModelParts::All, messages, warnings);

    for (const auto &[name, size] : gameTextures)
    {
        if (Texture::find(name.c_str()))
            continue; // compiled into the editor (an engine texture) or made above
        BakedArt art;
        if (placeholderArt(name, size.first, size.second, art))
            placeholders_.push_back(std::make_unique<RuntimeTexture>(std::move(art)));
        else
            messages.push_back("texture '" + name + "' (" + std::to_string(size.first) + "x" +
                               std::to_string(size.second) + ", drawn by game code) can't be shown in the editor");
    }

    for (const SoundFile &s : findSoundFiles(projectFolder + "/sounds"))
        soundNames_.push_back(s.name);
}

const BakedArt *ProjectAssets::art(const std::string &name) const
{
    for (const std::unique_ptr<RuntimeTexture> &t : art_)
        if (t->art().name == name)
            return &t->art();
    return nullptr;
}

std::vector<std::string> ProjectAssets::fileMessages(const std::string &path) const
{
    std::vector<std::string> out;
    for (const std::string &m : artMessages_)
        if (m.find(path) != std::string::npos)
            out.push_back(m.substr(m.find(path) + path.size()));
    return out;
}

std::vector<std::string> ProjectAssets::materialNames() const
{
    std::vector<std::string> out = materials_.names();
    if (models_)
        for (const std::string &n : models_->materialNames())
            out.push_back(n);
    return out;
}

std::vector<std::string> ProjectAssets::fontNames() const
{
    std::vector<std::string> out;
    for (const Font *f = Font::first(); f; f = f->next())
        out.push_back(f->name());
    return out;
}

std::optional<std::string> ProjectAssets::convertedScene(const std::string &name) const
{
    if (maps_)
        for (const auto &[n, json] : maps_->scenes())
            if (n == name)
                return json;
    if (models_)
        for (const auto &[n, json] : models_->scenes())
            if (n == name)
                return json;
    return std::nullopt;
}

std::vector<std::string> ProjectAssets::convertedSceneNames() const
{
    std::vector<std::string> out;
    if (maps_)
        for (const auto &s : maps_->scenes())
            out.push_back(s.first);
    if (models_)
        for (const auto &s : models_->scenes())
            if (s.first.find('/') == std::string::npos) // a model in a subfolder gives meshes, not a scene
                out.push_back(s.first);
    return out;
}

void ProjectAssets::addPendingType(const std::string &name, const std::string &base, const std::string &file, int line)
{
    gameTypes_.add({name, base, {}, {}, {}});
    CatalogType t;
    t.name = name;
    t.base = base;
    t.constructible = true;
    t.game = true;
    t.summary = "Being compiled: its own properties appear when the game's types are updated.";
    t.file = file;
    t.line = line;
    catalog_.add(std::move(t));
}
