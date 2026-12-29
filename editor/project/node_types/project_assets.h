// ProjectAssets: what the editor's preview needs from a game folder to load its
// scenes into the engine without building the game (docs/editor-plan.md, section 7.2):
//
//   game types   build/registry.json (written by the game's build): its node types as
//                data (GameTypeTable), shown as their engine bases
//   fonts        the engine's fonts/ and the game's, converted in memory (RuntimeFont)
//   art          art/, converted in memory (RuntimeTexture)
//   maps         maps/: tile sets, layers and the maps' scenes (RuntimeMaps)
//   materials    materials/*.material.json (RuntimeMaterials), for MeshInstance3D.materialOverride
//   models       models/: meshes, their textures and materials, and the models' scenes (RuntimeModels)
//   placeholders a stand-in for each texture registry.json lists that none of the above
//                made: textures drawn by game code, which the editor doesn't run
//   names        scenes and sounds, to check scene values against
//
// Everything it makes is registered with the engine (Texture::find, Font::find,
// TileMapData::find, StandardMaterial3D::find) while it lives. Unload the preview before reloading or destroying it.
//
// The editor loads in two steps (asset_loader.h): convert() on a worker thread makes plain data
// and registers nothing; adopt() on the user interface thread registers it. load() does both.

#pragma once

#include "duality/asset_pipeline/art/runtime_texture.h"
#include "duality/asset_pipeline/fonts/runtime_font.h"
#include "duality/asset_pipeline/maps/runtime_maps.h"
#include "duality/asset_pipeline/models/material_converter.h"
#include "duality/asset_pipeline/models/runtime_models.h"
#include "duality/asset_pipeline/scenes/game_type_table.h"
#include "editor/project/node_types/asset_loader.h"
#include "editor/project/node_types/type_catalog.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

class ProjectAssets
{
public:
    // Reads everything again. `engineFolder`: the duality folder (its fonts/).
    // Problems (a file that doesn't convert, no registry.json yet) go to `messages`.
    void load(const std::string &projectFolder, const std::string &engineFolder, std::vector<std::string> &messages);
    // The fonts, art, maps, materials, models and sound names, converted: any thread (it touches
    // no engine globals). `progress` (may be null) gets each file and stops it early when cancelled.
    // Set the 3D texture cache folder first (setTexture3DCacheFolder).
    static ConvertedAssets convert(const std::string &projectFolder, const std::string &engineFolder,
                                   AssetLoadProgress *progress);
    // The converters' settings for a project (its 3D texture cache), set before convert() starts.
    static void beforeConvert(const AssetLoadRequest &request);
    // Replaces the converted assets with these and registers them (the types stay: loadTypes).
    // Problems go to `messages`.
    void adopt(ConvertedAssets converted, std::vector<std::string> &messages);
    // Only the game's types and their docs (build/registry.json, build/docs.json), after
    // a `build registry` (registry_refresh.h). The art, fonts and maps stay.
    void loadTypes(const std::string &projectFolder, const std::string &engineFolder,
                   std::vector<std::string> &messages);
    // Pictures standing in for the textures game code draws (registry.json lists them), for those that have
    // none yet. adopt() does this; call it after a loadTypes() that adopt() doesn't follow.
    void addPlaceholders(std::vector<std::string> &messages);
    void clear();
    // Whether adopt() or load() has run since the last clear().
    bool hasAssets() const { return hasAssets_; }
    // A game class just written (attach script), known by name and base until the next
    // loadTypes: the preview shows it as its base, the inspector the base's properties.
    void addPendingType(const std::string &name, const std::string &base, const std::string &file, int line);

    const GameTypeTable &gameTypes() const { return gameTypes_; }
    // Every type, engine and game, with docs (the add-node dialog, the inspector).
    const TypeCatalog &catalog() const { return catalog_; }
    bool hasGameTypes() const { return hasGameTypes_; }

    // A texture made from art/ by name ("characters/robot"), as the build converts it; nullptr
    // if there's none (a file that didn't convert).
    const BakedArt *art(const std::string &name) const;
    // What the converters said about a file ("art/robot.png", from the project folder): its
    // errors and warnings, without the path.
    std::vector<std::string> fileMessages(const std::string &path) const;

    // For the converter's checks (scene_converter.h).
    std::vector<std::string> fontNames() const;
    const std::vector<std::string> &soundNames() const { return soundNames_; }
    std::vector<std::string> mapLayerNames() const { return maps_ ? maps_->layerNames() : std::vector<std::string>{}; }
    // A scene the converters make (a map's or a model's: its JSON) by name, for instances; nullopt
    // if there is none.
    std::optional<std::string> convertedScene(const std::string &name) const;
    std::vector<std::string> convertedSceneNames() const;
    // A material file as edited, in place of the loaded one: nodes find it when the preview is built
    // again. False if that file isn't loaded (new, or it had an error): reload the assets.
    bool replaceMaterial(const ConvertedMaterial &material) { return materials_.replace(material); }
    std::vector<std::string> materialNames() const; // the files' and the models' own

private:
    // registry.json and docs.json into gameTypes_ and catalog_, and the textures game code draws
    // into gameTextures_.
    void readTypes(const std::string &projectFolder, const std::string &engineFolder, std::vector<std::string> &messages);
    void clearConverted(); // everything adopt() replaces
    GameTypeTable gameTypes_;
    std::vector<std::pair<std::string, std::pair<int, int>>> gameTextures_; // (name, (width, height)), for placeholders
    bool hasAssets_ = false;
    TypeCatalog catalog_;
    bool hasGameTypes_ = false;
    std::vector<std::string> soundNames_;
    std::vector<std::unique_ptr<RuntimeFont>> fonts_;
    std::vector<std::unique_ptr<RuntimeTexture>> art_;
    std::vector<std::string> artMessages_; // the art converter's errors and warnings, with their paths
    std::vector<std::unique_ptr<RuntimeTexture>> placeholders_;
    std::unique_ptr<RuntimeMaps> maps_;
    RuntimeMaterials materials_; // materials/ (after the art: they name textures)
    std::unique_ptr<RuntimeModels> models_; // models/ (after the materials: a file replaces a model's)
};
