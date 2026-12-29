#include "editor/project/node_types/project_assets.h"

#include "duality/asset_pipeline/art/texture_3d_converter.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/nodes/object/registry.h"
#include "duality/asset_pipeline/source_code/doc_extractor.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/sound/sound_converter.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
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

void ProjectAssets::clearConverted()
{
    models_.reset(); // its materials name its textures
    maps_.reset(); // before the art and fonts: nothing else refers to them, but keep the order tidy
    materials_.clear();
    placeholders_.clear();
    art_.clear();
    artMessages_.clear();
    fonts_.clear();
    soundNames_.clear();
    hasAssets_ = false;
}

void ProjectAssets::clear()
{
    clearConverted();
    gameTypes_ = GameTypeTable();
    gameTextures_.clear();
    catalog_ = TypeCatalog();
    hasGameTypes_ = false;
}

void ProjectAssets::readTypes(const std::string &projectFolder, const std::string &engineFolder,
                              std::vector<std::string> &messages)
{
    gameTypes_ = GameTypeTable();
    catalog_ = TypeCatalog();
    hasGameTypes_ = false;
    std::string registry;
    std::vector<std::pair<std::string, std::pair<int, int>>> &gameTextures = gameTextures_;
    gameTextures.clear();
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
        messages.push_back("the game's node types aren't compiled yet: until they are, its own nodes show as plain ones and "
                           "scenes aren't checked");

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
    beforeConvert({projectFolder, engineFolder});
    readTypes(projectFolder, engineFolder, messages);
    adopt(convert(projectFolder, engineFolder, nullptr), messages);
}

void ProjectAssets::beforeConvert(const AssetLoadRequest &request)
{
    // The build's cache of 3D texture encodings (duality.mk's TEXTURE_CACHE): without it the models'
    // Compressed4x4 textures are encoded again on every open, about 36 s for examples/hedge_wizard.
    setTexture3DCacheFolder(request.projectFolder + "/build/texture_cache");
}

ConvertedAssets ProjectAssets::convert(const std::string &projectFolder, const std::string &engineFolder,
                                       AssetLoadProgress *progress)
{
    // Only the asset pipeline's converters and files here: no registry, no Texture::find.
    ConvertedAssets c;
    std::vector<std::string> warnings;
    c.fonts = convertFontFolders({engineFolder + "/fonts", projectFolder + "/fonts"}, c.messages);

    const std::string artRoot = projectFolder + "/art", mapRoot = projectFolder + "/maps",
                      materialRoot = projectFolder + "/materials", modelRoot = projectFolder + "/models";
    const std::vector<std::string> artFiles = findArtFiles(artRoot), mapFiles = findMapFiles(mapRoot),
                                   materialFiles = findMaterialFiles(materialRoot), modelFiles = findModelFiles(modelRoot);
    const int total = int(artFiles.size() + mapFiles.size() + materialFiles.size() + modelFiles.size());
    int done = 0;
    // Before each file: report it, and stop if cancelled (what is converted so far is thrown away).
    auto next = [&](const std::string &path) {
        if (progress)
            progress->set(path.substr(std::min(path.size(), projectFolder.size() + 1)), done++, total);
        return !progress || !progress->cancelled();
    };

    for (const std::string &path : artFiles)
    {
        if (!next(path))
            return c;
        BakedArt art;
        std::vector<std::string> errors, artWarnings;
        if (convertArtFile(artRoot, path, art, errors, artWarnings))
            c.art.push_back(std::move(art));
        c.messages.insert(c.messages.end(), errors.begin(), errors.end());
        c.artMessages.insert(c.artMessages.end(), errors.begin(), errors.end());
        c.artMessages.insert(c.artMessages.end(), artWarnings.begin(), artWarnings.end());
    }
    for (const std::string &path : mapFiles)
    {
        if (!next(path))
            return c;
        ConvertedMap map;
        if (convertMapFile(mapRoot, path, map, c.maps.tileSets, c.messages, warnings))
            c.maps.maps.push_back(std::move(map));
    }
    for (const std::string &path : materialFiles)
    {
        if (!next(path))
            return c;
        ConvertedMaterial material; // texture names checked by the build
        if (convertMaterialFile(materialRoot, path, {}, material, c.messages))
            c.materials.push_back(std::move(material));
    }
    for (const std::string &path : modelFiles)
    {
        if (!next(path))
            return c;
        ConvertedModel model;
        if (convertModelFile(modelRoot, path, ModelParts::All, model, c.messages, warnings))
            c.models.push_back(std::move(model));
    }
    if (progress)
        progress->set("", done, total);

    for (const SoundFile &s : findSoundFiles(projectFolder + "/sounds"))
        c.soundNames.push_back(s.name);
    return c;
}

void ProjectAssets::adopt(ConvertedAssets c, std::vector<std::string> &messages)
{
    clearConverted();
    messages.insert(messages.end(), c.messages.begin(), c.messages.end());
    for (BakedFont &baked : c.fonts)
        if (!Font::find(baked.name.c_str())) // compiled in (an engine font), or an earlier folder's
            fonts_.push_back(std::make_unique<RuntimeFont>(std::move(baked)));
    for (BakedArt &art : c.art)
        art_.push_back(std::make_unique<RuntimeTexture>(std::move(art)));
    artMessages_ = std::move(c.artMessages);
    maps_ = std::make_unique<RuntimeMaps>();
    maps_->adopt(std::move(c.maps));
    for (const ConvertedMaterial &m : c.materials)
        materials_.add(m);
    models_ = std::make_unique<RuntimeModels>();
    models_->adopt(std::move(c.models), ModelParts::All);
    addPlaceholders(messages);
    soundNames_ = std::move(c.soundNames);
    hasAssets_ = true;
}

void ProjectAssets::addPlaceholders(std::vector<std::string> &messages)
{
    for (const auto &[name, size] : gameTextures_)
    {
        if (Texture::find(name.c_str()))
            continue; // compiled into the editor (an engine texture), from art/ or added before
        BakedArt art;
        if (placeholderArt(name, size.first, size.second, art))
            placeholders_.push_back(std::make_unique<RuntimeTexture>(std::move(art)));
        else
            messages.push_back("texture '" + name + "' (" + std::to_string(size.first) + "x" +
                               std::to_string(size.second) + ", drawn by game code) can't be shown in the editor");
    }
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
