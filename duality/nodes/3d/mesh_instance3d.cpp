#include "duality/nodes/3d/mesh_instance3d.h"

#include "duality/render/textures/texture.h"

DL_TYPE(MeshInstance3D,
        DL_FIELD(mesh),
        DL_FIELD(materialOverride),
        DL_FIELD(layers));

namespace {
constexpr StandardMaterial3D DEFAULT_MATERIAL{};
} // namespace

const StandardMaterial3D &MeshInstance3D::material(int surface) const
{
    if (materialOverride)
        return *materialOverride;
    if (surface >= 0 && surface < Mesh::MAX_SURFACES && surfaceMaterials_[surface] && materialsOf_ == mesh)
        return *surfaceMaterials_[surface];
    return DEFAULT_MATERIAL;
}

// A surface names its material; finding it also finds the material's texture (MaterialEntry).
void MeshInstance3D::findSurfaceMaterials()
{
    if (materialsOf_ == mesh)
        return;
    materialsOf_ = mesh;
    for (int i = 0; i < Mesh::MAX_SURFACES; i++)
    {
        const uint32_t id = mesh && i < mesh->surfaceCount ? mesh->surfaces[i].materialId : 0;
        surfaceMaterials_[i] = id ? StandardMaterial3D::find(id) : nullptr;
    }
}

// One texture per surface (the same one twice is acquired twice: the count is per texture).
void MeshInstance3D::holdTextures()
{
    findSurfaceMaterials();
    const int surfaces = mesh ? mesh->surfaceCount : 0;
    for (int i = 0; i < Mesh::MAX_SURFACES; i++)
    {
        Texture *want = i < surfaces && (i == 0 || !materialOverride) ? material(i).albedoTexture : nullptr;
        if (want == heldTextures_[i])
            continue;
        if (want)
            want->acquireQuad(); // before the release: a texture moving between slots stays uploaded
        if (heldTextures_[i])
            heldTextures_[i]->releaseQuad();
        heldTextures_[i] = want;
    }
}

void MeshInstance3D::releaseTextures()
{
    for (Texture *&t : heldTextures_)
    {
        if (t)
            t->releaseQuad();
        t = nullptr;
    }
}

void MeshInstance3D::engineEnterTree()
{
    Node3D::engineEnterTree();
    holdTextures();
}

void MeshInstance3D::engineExitTree()
{
    releaseTextures();
    Node3D::engineExitTree();
}

// A script may have changed the mesh, the material, or the material its texture.
void MeshInstance3D::engineProcess()
{
    Node3D::engineProcess();
    holdTextures();
}
