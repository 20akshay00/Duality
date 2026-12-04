#include "duality/tools/runtime_models.h"

#include "duality/core/hash.h"

#include <cmath>

RuntimeModels::~RuntimeModels() { clear(); }

void RuntimeModels::clear()
{
    materials_.clear();
    for (HeldMesh &m : meshes_)
        m.entry.reset(); // leave the list first
    meshes_.clear();
    textures_.clear();
    textureNames_.clear();
    scenes_.clear();
}

void RuntimeModels::load(const std::string &root, ModelParts parts, std::vector<std::string> &errors,
                         std::vector<std::string> &warnings)
{
    for (ConvertedModel &model : convertModelFolder(root, parts, errors, warnings))
    {
        scenes_.emplace_back(model.name, model.sceneJson);
        textureNames_.insert(textureNames_.end(), model.textureNames.begin(), model.textureNames.end());
        for (const ConvertedMaterial &m : model.materials)
            if (!StandardMaterial3D::find(m.name.c_str())) // a material file of that name replaces it
                materials_.add(m);
        for (BakedArt &art : model.textures)
            textures_.push_back(std::make_unique<RuntimeTexture>(std::move(art)));

        auto fx = [](double v) { return fx12::fromRaw(int32_t(std::lround(v * 4096))); };
        if (parts == ModelParts::Names)
            for (const std::string &name : model.meshNames)
            {
                HeldMesh &h = meshes_.emplace_back();
                h.name = name;
                h.mesh = Mesh{h.name.c_str(), core::hashName(h.name.c_str()), nullptr, 0, 0, 0, 0, AABB{}};
                h.entry = std::make_unique<MeshEntry>(h.mesh);
            }
        for (ConvertedMesh &converted : model.meshes)
        {
            HeldMesh &h = meshes_.emplace_back();
            h.name = converted.name;
            for (ConvertedSurface &s : converted.surfaces)
                h.words.push_back(std::move(s.words));
            for (size_t i = 0; i < converted.surfaces.size(); i++)
            {
                const ConvertedSurface &s = converted.surfaces[i];
                h.surfaces.push_back(MeshSurface{h.words[i].data(), int(h.words[i].size()), s.polygons, s.vertices,
                                                 s.material.empty() ? 0 : core::hashName(s.material.c_str())});
            }
            const double *lo = converted.boundsMin, *hi = converted.boundsMax;
            h.mesh = Mesh{h.name.c_str(),
                          core::hashName(h.name.c_str()),
                          h.surfaces.data(),
                          int(h.surfaces.size()),
                          converted.polygons(),
                          converted.vertices(),
                          converted.scaleShift,
                          AABB{{fx(lo[0]), fx(lo[1]), fx(lo[2])}, {fx(hi[0] - lo[0]), fx(hi[1] - lo[1]), fx(hi[2] - lo[2])}}};
            h.entry = std::make_unique<MeshEntry>(h.mesh);
        }
    }
}

std::vector<std::string> RuntimeModels::meshNames() const
{
    std::vector<std::string> names;
    for (const HeldMesh &m : meshes_)
        names.push_back(m.name);
    return names;
}

std::vector<std::string> RuntimeModels::textureNames() const { return textureNames_; }
