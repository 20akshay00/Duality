// AssetCosts: what the art and model runs leave for the scene run's budgets (scenes/scene_budget.h): each 3D
// texture's upload size and each mesh's polygons, vertices and surface materials. Written beside the run's
// .cpp as NAME.costs.json, so the scene run adds up a scene without converting art or models again (the
// model run takes about 30 s on the look test).

#pragma once

#include "duality/platform/three_d/texel_format.h"

#include <map>
#include <string>
#include <vector>

// One texture's 3D form as the engine uploads it (textures_3d::upload, uploadSpriteTiles).
struct TextureUploadSize
{
    TexelFormat format = TexelFormat::Palette256;
    int width = 0, height = 0, frames = 1;
    int paletteColours = 0; // entries of palette memory; 0: none
    bool operator==(const TextureUploadSize &) const = default;
};

struct MeshCost
{
    int polygons = 0, vertices = 0;
    std::vector<std::string> surfaceMaterials; // one per surface ("" none)
    bool operator==(const MeshCost &) const = default;
};

struct AssetCosts
{
    std::map<std::string, TextureUploadSize> textures;
    std::map<std::string, MeshCost> meshes;
};

std::string assetCostsJson(const AssetCosts &costs);
// Adds the file's entries to `out`; false if it isn't one.
bool parseAssetCosts(const std::string &text, AssetCosts &out);
// NAME.cpp -> NAME.costs.json.
std::string assetCostsPath(const std::string &cppPath);
