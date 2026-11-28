#include "duality/render/sprite_palettes.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"

#include <cstring>

namespace {

struct Slot
{
    const uint16_t *colors = nullptr;
    int count = 0;
    int users = 0;
};

Slot slots[ENGINE_COUNT][2][sprite_palettes::SLOTS]; // [screen][format][slot]
Slot bgSlots[ENGINE_COUNT][sprite_palettes::SLOTS];  // background images' extended palettes

const char *screenName(Engine s) { return s == Engine::Main ? "top" : "bottom"; }

bool sameColours(const Slot &slot, const uint16_t *colors, int count)
{
    return slot.count == count &&
           (slot.colors == colors || std::memcmp(slot.colors, colors, size_t(count) * sizeof(uint16_t)) == 0);
}

} // namespace

namespace sprite_palettes {

int acquire(Engine screen, SpriteFormat format, const uint16_t *colors, int count)
{
    const bool four = format == SpriteFormat::Bpp4;
    DL_ASSERT(count >= 0 && count <= (four ? 15 : 255), "sprite palette: %d colours for %s", count,
              four ? "4bpp (at most 15)" : "8bpp (at most 255)");
    Slot *list = slots[int(screen)][int(format)];
    const int first = four ? 0 : 1; // 8bpp slot 0 is the shared palette
    int free = -1;
    for (int i = first; i < SLOTS; i++)
    {
        if (list[i].users > 0 && sameColours(list[i], colors, count))
        {
            list[i].users++;
            return i;
        }
        if (list[i].users == 0 && free < 0)
            free = i;
    }
    DL_ASSERT(free >= 0, "no free %s sprite palette on the %s screen: %d textures with different colours are shown",
              four ? "4bpp" : "8bpp", screenName(screen), SLOTS - first);
    list[free] = {colors, count, 1};
    if (four)
        platform::setSpritePalette(screen, free * 16 + 1, colors, count);
    else
        platform::setSpriteExtPalette(screen, free, 1, colors, count);
    return free;
}

void release(Engine screen, SpriteFormat format, int slot)
{
    Slot &s = slots[int(screen)][int(format)][slot];
    DL_ASSERT(s.users > 0, "sprite palette %d released more often than acquired", slot);
    s.users--;
}

int acquireBackground(Engine screen, const uint16_t *colors, int count)
{
    DL_ASSERT(count >= 0 && count <= 255, "background palette: %d colours (at most 255)", count);
    Slot *list = bgSlots[int(screen)];
    int free = -1;
    for (int i = 0; i < SLOTS; i++)
    {
        if (list[i].users > 0 && sameColours(list[i], colors, count))
        {
            list[i].users++;
            return i;
        }
        if (list[i].users == 0 && free < 0)
            free = i;
    }
    DL_ASSERT(free >= 0, "no free background palette on the %s screen: %d images with different colours are in use",
              screenName(screen), SLOTS);
    list[free] = {colors, count, 1};
    platform::setBgExtPalette(screen, free, 1, colors, count);
    return free;
}

void releaseBackground(Engine screen, int slot)
{
    Slot &s = bgSlots[int(screen)][slot];
    DL_ASSERT(s.users > 0, "background palette %d released more often than acquired", slot);
    s.users--;
}

int usedBackground(Engine screen)
{
    int n = 0;
    for (const Slot &s : bgSlots[int(screen)])
        n += s.users > 0;
    return n;
}

SlotContents contents(Engine screen, SpriteFormat format, int slot)
{
    const Slot &s = slots[int(screen)][int(format)][slot];
    return s.users > 0 ? SlotContents{s.users, s.count, s.colors} : SlotContents{};
}

SlotContents contentsBackground(Engine screen, int slot)
{
    const Slot &s = bgSlots[int(screen)][slot];
    return s.users > 0 ? SlotContents{s.users, s.count, s.colors} : SlotContents{};
}

int used(Engine screen, SpriteFormat format)
{
    int n = 0;
    for (const Slot &s : slots[int(screen)][int(format)])
        n += s.users > 0;
    return n;
}

} // namespace sprite_palettes
