#include "duality/nodes/3d/mesh_instance3d.h"

#include "duality/render/texture.h"

DL_TYPE(MeshInstance3D,
        DL_FIELD(mesh),
        DL_FIELD(materialOverride),
        DL_FIELD(layers));

namespace {
constexpr StandardMaterial3D DEFAULT_MATERIAL{};
} // namespace

const StandardMaterial3D &MeshInstance3D::material() const
{
    return materialOverride ? *materialOverride : DEFAULT_MATERIAL;
}

void MeshInstance3D::holdTexture(Texture *texture)
{
    if (texture == heldTexture_)
        return;
    if (heldTexture_)
        heldTexture_->releaseQuad();
    heldTexture_ = texture;
    if (heldTexture_)
        heldTexture_->acquireQuad();
}

void MeshInstance3D::engineEnterTree()
{
    Node3D::engineEnterTree();
    holdTexture(material().albedoTexture);
}

void MeshInstance3D::engineExitTree()
{
    holdTexture(nullptr);
    Node3D::engineExitTree();
}

// A script may have changed the material, or the material its texture.
void MeshInstance3D::engineProcess()
{
    Node3D::engineProcess();
    holdTexture(material().albedoTexture);
}
