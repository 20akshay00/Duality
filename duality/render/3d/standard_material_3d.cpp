#include "duality/render/3d/standard_material_3d.h"

#include "duality/core/hash.h"
#include "duality/render/textures/texture.h"

namespace {
// The list of named materials. constinit: valid before any entry's constructor runs.
constinit MaterialEntry *materialList = nullptr;
} // namespace

MaterialEntry::MaterialEntry(const char *name, StandardMaterial3D &material, uint32_t albedoTextureId)
    : name_(name), id_(core::hashName(name)), material_(&material), albedoTextureId_(albedoTextureId),
      next_(materialList)
{
    materialList = this;
}

MaterialEntry::~MaterialEntry()
{
    for (MaterialEntry **link = &materialList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

MaterialEntry *MaterialEntry::first() { return materialList; }

StandardMaterial3D &MaterialEntry::material() const
{
    if (albedoTextureId_ && !material_->albedoTexture)
        material_->albedoTexture = Texture::find(albedoTextureId_); // named: found once the textures exist
    return *material_;
}

StandardMaterial3D *StandardMaterial3D::find(uint32_t id)
{
    for (MaterialEntry *e = materialList; e; e = e->next())
        if (e->id() == id)
            return &e->material();
    return nullptr;
}

StandardMaterial3D *StandardMaterial3D::find(const char *name) { return find(core::hashName(name)); }

const char *StandardMaterial3D::nameOf(const StandardMaterial3D *material)
{
    for (MaterialEntry *e = materialList; e; e = e->next())
        if (&e->material() == material)
            return e->name();
    return nullptr;
}
