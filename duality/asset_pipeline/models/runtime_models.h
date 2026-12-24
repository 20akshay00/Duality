// RuntimeModels: a game's models converted while the program runs, instead of compiled into it
// from a generated models.cpp (model_converter.h). PC only: dlscene's scene run (names only, to
// check scenes), the editor (whole meshes and textures), like RuntimeMaps (runtime_maps.h).
//
// For every model under the folder it makes what models.cpp and materials.cpp would define: its
// meshes (MeshEntry: Mesh::find finds them), its skeleton and animations (SkeletonEntry,
// AnimationEntry), its textures (RuntimeTexture), and its materials that
// no material file replaces (load the files' RuntimeMaterials first). It also keeps each model's
// scene (its JSON), for scenes that place a model as an instance.
//
// With ModelParts::Names the meshes are registered empty (no surfaces): enough for a scene's
// "mesh" to be checked, nothing to draw.
//
// Destroy it only when no node uses its meshes, textures or materials (unload the scene first).

#pragma once

#include "duality/asset_pipeline/art/runtime_texture.h"
#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/render/3d/animation_data.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/skeleton_data.h"

#include <list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class RuntimeModels
{
public:
    RuntimeModels() = default;
    RuntimeModels(const RuntimeModels &) = delete;
    RuntimeModels &operator=(const RuntimeModels &) = delete;
    ~RuntimeModels();

    void load(const std::string &root, ModelParts parts, std::vector<std::string> &errors,
              std::vector<std::string> &warnings);
    // Registers models converted earlier (convertModelFile), as load() does. The editor converts
    // on a worker thread and registers on its own.
    void adopt(std::vector<ConvertedModel> models, ModelParts parts);
    void clear();

    const std::vector<std::pair<std::string, std::string>> &scenes() const { return scenes_; } // name -> JSON
    std::vector<std::string> meshNames() const;
    std::vector<std::string> textureNames() const;
    std::vector<std::string> materialNames() const { return materials_.names(); }

private:
    struct HeldMesh
    {
        std::string name;
        std::vector<std::vector<uint32_t>> words;
        std::vector<MeshSurface> surfaces;
        Mesh mesh{};
        std::unique_ptr<MeshEntry> entry;
    };
    std::list<HeldMesh> meshes_; // stable addresses: the entries point into them
    struct HeldSkeleton
    {
        ConvertedSkeleton converted;
        std::vector<const char *> boneNames;
        std::vector<int8_t> parents;
        SkeletonData skeleton{};
        std::unique_ptr<SkeletonEntry> entry;
    };
    std::list<HeldSkeleton> skeletons_;
    struct HeldAnimation
    {
        ConvertedAnimation converted;
        std::vector<AnimationMarker> markers; // names point into converted
        AnimationData animation{};
        std::unique_ptr<AnimationEntry> entry;
    };
    std::list<HeldAnimation> animations_;
    struct HeldCollisionMesh
    {
        ConvertedCollisionMesh converted; // empty when loaded with names only
        CollisionMesh mesh{};
        std::unique_ptr<CollisionMeshEntry> entry;
    };
    std::list<HeldCollisionMesh> collisionMeshes_;
    std::vector<std::unique_ptr<RuntimeTexture>> textures_;
    std::vector<std::string> textureNames_;
    RuntimeMaterials materials_;
    std::vector<std::pair<std::string, std::string>> scenes_;
};
