// What a scene asks of the DS at once, added up at build time (G2, docs/engine-gaps-plan.md): the
// polygons and vertices it can draw in a frame, and where its textures go in 3D texture memory under its
// VRAM recipe. dlscene's scene run fails a scene whose textures don't fit (the DS would panic loading it)
// and warns past 90 % of 2048 polygons or 6144 vertices; the editor shows the same totals.
//
// The scene is walked as its file says, instances included: every MeshInstance3D, Particles3D and
// sprite drawn through 3D counts, visible or not. Textures are placed by the engine's own books
// (platform/three_d/texture_memory.h), one placement per distinct texture, in tree order. So the polygon total is
// an upper bound (culling and hidden nodes draw less), and nodes code adds while the game runs are not in
// it.

#pragma once

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/models/effect_converter.h"
#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/asset_pipeline/project/asset_costs.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/platform/three_d/texel_format.h"
#include "duality/platform/vram_recipe.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

// What the walk needs to know about the game's assets, by name.
struct SceneBudgetBook
{
    struct EffectCost
    {
        int particles = 0; // the most alive at once, all layers (ParticleEmitter::capacityWanted)
        std::string texture;
    };
    std::map<std::string, TextureUploadSize> textures;
    std::map<std::string, MeshCost> meshes;
    std::map<std::string, std::string> materialTextures; // material -> its albedo texture
    std::map<std::string, EffectCost> effects;
};

// The book from what the converters made: the art folder's textures, the model run's costs (meshes and
// textures: modelCosts), the models' materials (ModelParts::Names is enough), the material files' and
// the effects.
SceneBudgetBook makeSceneBudgetBook(const std::vector<BakedArt> &art, const AssetCosts &modelCosts,
                                    const std::vector<ConvertedModel> &models,
                                    const std::vector<ConvertedMaterial> &materials,
                                    const std::vector<ConvertedEffect> &effects);
// The same, reading the art, material and effect folders (empty: none). Their problems are their own
// runs' to report, so they are dropped here.
SceneBudgetBook loadSceneBudgetBook(const std::string &artRoot, const AssetCosts &modelCosts,
                                    const std::vector<ConvertedModel> &models, const std::string &materialRoot,
                                    const std::string &effectRoot);

// The same from what this program has registered (Texture, MeshEntry, MaterialEntry, ParticleEffect): the
// editor's in-memory assets, without converting anything again.
SceneBudgetBook registeredSceneBudgetBook();

// The node types the walk counts, and a type's nearest one among them.
enum class BudgetedNode { Other, Mesh, Particles, Sprite, Sprite3D, RearPlane };
using BudgetedNodeOf = std::function<BudgetedNode(const std::string &type)>;
// From this program's registry: game types count as the engine type they derive from.
BudgetedNode registeredBudgetedNode(const std::string &type);

struct PlacedTexture
{
    std::string name; // a texture's, or "rear plane"
    int texelSlot = -1, texelBytes = 0;
    int indexBytes = 0; // Compressed4x4's block indices, in slot 1
    int paletteBytes = 0;
};

struct SceneBudget
{
    int polygons = 0, vertices = 0; // the most it can draw in a frame (an upper bound: see above)
    uint8_t slotMask = 0;           // the texture slots the recipe maps
    int slotBytes[4] = {};          // taken in each 128 KB slot
    int paletteBytes = 0, paletteBytesMapped = 0;
    std::vector<PlacedTexture> placed;
    std::vector<std::string> errors;   // textures that don't fit: the DS would panic
    std::vector<std::string> warnings; // near the polygon, vertex or group-membership limit
    int groupMemberships = 0;          // the nodes' "groups" entries, instances included (errs high)
    bool threeD() const { return polygons > 0 || !placed.empty(); }
};

// `projectRecipe`: what a scene without its own "vramRecipe" gets.
SceneBudget sceneBudget(const std::string &sceneJson, const SceneSource &sources, const SceneBudgetBook &book,
                        const VramRecipe &projectRecipe, const BudgetedNodeOf &kindOf = registeredBudgetedNode);

// "scenes/play: at most 1436 polygons (70 %), 3010 vertices (49 %) a frame (fewer when culled); 3D textures
// slot 0 96/128 KB, slot 1 48/128 KB, palettes 1.2/96 KB".
std::string sceneBudgetLine(const std::string &where, const SceneBudget &budget);
