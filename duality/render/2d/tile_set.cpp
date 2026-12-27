#include "duality/render/2d/tile_set.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"

namespace {

// Every TileSet constructed, by name (globals, like textures): a function-local
// static, valid before any static constructor uses it.
TileSet *&tileSets()
{
    static TileSet *first = nullptr;
    return first;
}

} // namespace

// --- TileSet -------------------------------------------------------------------------------

TileSet::TileSet(const char *name, Texture &image, int tileSize, int columns, int tileCount, const TileSetTables &tables)
    : name_(name), id_(core::hashName(name)), image_(&image), tileSize_(tileSize), columns_(columns),
      tileCount_(tileCount), tables_(tables)
{
    DL_ASSERT(tileSize == 8 || tileSize == 16 || tileSize == 32, "tile set '%s': tiles of %d px (8, 16 or 32)", name,
              tileSize);
    for (int i = 0; i < tables.animationCount; i++)
        DL_ASSERT(tables.animations[i].frameCount > 0 && tables.animations[i].period > 0,
                  "tile set '%s': tile %d's animation has no frames", name, int(tables.animations[i].tile));
    DL_ASSERT(!tables.shapes || tables.firstShape, "tile set '%s': collision shapes without their index", name);
    for (int i = 0, n = tables.shapes ? tables.firstShape[tileCount] : 0; i < n; i++)
        hasAreaShapes_ = hasAreaShapes_ || tables.shapes[i].area;
    next_ = tileSets();
    tileSets() = this;
}

TileSet::~TileSet()
{
    for (TileSet **p = &tileSets(); *p; p = &(*p)->next_)
        if (*p == this)
        {
            *p = next_;
            return;
        }
}

const TileSet *TileSet::find(uint32_t id)
{
    for (const TileSet *t = tileSets(); t; t = t->next_)
        if (t->id_ == id)
            return t;
    return nullptr;
}

const TileSet *TileSet::find(const char *name) { return find(core::hashName(name)); }

uint16_t TileSet::cell(int tile, int cx, int cy) const
{
    const int k = cellsPerTile();
    const int col = (tile % columns_) * k + cx, row = (tile / columns_) * k + cy;
    const int cellsWide = (image_->width() + 7) / 8;
    return image_->data()->map[row * cellsWide + col];
}

namespace {

// The frame of an animation showing at `clock`: its index, and for how many ticks it
// has been showing.
struct ShownFrame
{
    int index;
    uint32_t shownFor;
};

ShownFrame shownFrame(const TileAnimation &a, uint32_t clock)
{
    uint32_t t = clock % a.period;
    for (int i = 0; i < a.frameCount; i++)
    {
        if (t < a.frames[i].duration)
            return {i, t};
        t -= a.frames[i].duration;
    }
    return {0, 0}; // not reached: the frames add up to the period
}

} // namespace

int TileSet::shownTile(int tile, uint32_t clock) const
{
    for (int i = 0; i < tables_.animationCount; i++)
        if (tables_.animations[i].tile == tile)
            return tables_.animations[i].frames[shownFrame(tables_.animations[i], clock).index].tile;
    return tile;
}

bool TileSet::isAnimated(int tile) const
{
    for (int i = 0; i < tables_.animationCount; i++)
        if (tables_.animations[i].tile == tile)
            return true;
    return false;
}

int TileSet::collisionShapes(int tile, const TileCollisionShape *&first) const
{
    if (!tables_.shapes || tile < 0 || tile >= tileCount_)
        return 0;
    first = tables_.shapes + tables_.firstShape[tile];
    return tables_.firstShape[tile + 1] - tables_.firstShape[tile];
}

uint32_t TileSet::lastAnimationChange(uint32_t clock) const
{
    // The latest tick at which an animation's shown frame began.
    uint32_t last = 0;
    for (int i = 0; i < tables_.animationCount; i++)
    {
        const uint32_t began = clock - shownFrame(tables_.animations[i], clock).shownFor;
        last = began > last ? began : last;
    }
    return last;
}

const TileCustomDataLayer *TileSet::customData(uint32_t id) const
{
    for (int i = 0; i < tables_.customDataCount; i++)
        if (tables_.customData[i].id == id)
            return &tables_.customData[i];
    return nullptr;
}

// --- TileData ------------------------------------------------------------------------------

namespace {

const char *typeName(CustomDataType t)
{
    switch (t)
    {
    case CustomDataType::Int: return "int";
    case CustomDataType::Bool: return "bool";
    case CustomDataType::Fx12: return "float";
    case CustomDataType::String: return "string";
    }
    return "?";
}

} // namespace

bool TileData::hasCustomData(const char *name) const
{
    return tileSet_ && tileSet_->customData(core::hashName(name));
}

int32_t TileData::value(const char *name, CustomDataType type) const
{
    if (!tileSet_)
        return 0;
    const TileCustomDataLayer *d = tileSet_->customData(core::hashName(name));
    DL_ASSERT(d, "tile set '%s' has no custom data '%s' (Tiled: a tile property of that name)", tileSet_->name(),
              name);
    DL_ASSERT(d->type == type, "tile set '%s': custom data '%s' is a %s, read as a %s", tileSet_->name(), name,
              typeName(d->type), typeName(type));
    return tile_ >= 0 && tile_ < tileSet_->tileCount() && d->values ? d->values[tile_] : 0;
}

int TileData::customInt(const char *name) const { return value(name, CustomDataType::Int); }
bool TileData::customBool(const char *name) const { return value(name, CustomDataType::Bool) != 0; }
fx12 TileData::customFx12(const char *name) const { return fx12::fromRaw(value(name, CustomDataType::Fx12)); }

const char *TileData::customString(const char *name) const
{
    if (!tileSet_)
        return "";
    const TileCustomDataLayer *d = tileSet_->customData(core::hashName(name));
    DL_ASSERT(d, "tile set '%s' has no custom data '%s' (Tiled: a tile property of that name)", tileSet_->name(),
              name);
    DL_ASSERT(d->type == CustomDataType::String, "tile set '%s': custom data '%s' is a %s, read as a string",
              tileSet_->name(), name, typeName(d->type));
    return tile_ >= 0 && tile_ < tileSet_->tileCount() && d->strings ? d->strings[tile_] : "";
}
