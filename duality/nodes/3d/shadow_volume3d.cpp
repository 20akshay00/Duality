#include "duality/nodes/3d/shadow_volume3d.h"

#include "duality/nodes/3d/mesh_instance3d.h"

DL_TYPE(ShadowVolume3D,
        DL_FIELD(mesh),
        DL_FIELD(shadowColor));

const Mesh *ShadowVolume3D::volumeMesh() const
{
    static const Mesh *const cylinder = Mesh::find("CylinderMesh");
    return mesh ? mesh : cylinder;
}

const StandardMaterial3D &ShadowVolume3D::material() const
{
    const MeshInstance3D *caster = parent() ? parent()->as<MeshInstance3D>() : nullptr;
    const uint8_t id = caster ? caster->material(0).polygonId : 0;
    material_.albedoColor = shadowColor;
    material_.shadingMode = ShadingMode::Unshaded;
    material_.shadowVolume = true;
    // The caster's outline colour too: the renderer turns both into the same polygon ID.
    material_.outlineColor = caster ? caster->material(0).outlineColor : Color(0, 0);
    material_.polygonId = uint8_t(id == 0 && material_.outlineColor.alpha == 0 ? 1 : id);
    return material_;
}
