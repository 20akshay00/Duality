#include "duality/render/textures/sprite_palettes.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/textures_3d.h"

#include <cstring>
#include <initializer_list>

namespace {

struct Slot
{
    const uint16_t *colors = nullptr;
    int count = 0;
    int users = 0;
    bool exclusive = false; // a tinted copy: never shared
    const PaletteCycle *cycles = nullptr;
    int cycleCount = 0;
};

Slot slots[ENGINE_COUNT][2][sprite_palettes::SLOTS]; // [screen][format][slot]
Slot bgSlots[ENGINE_COUNT][sprite_palettes::SLOTS];  // background images' extended palettes

const char *screenName(Engine s) { return s == Engine::Main ? "top" : "bottom"; }

Color tints[ENGINE_COUNT] = {Color::white(), Color::white()};
uint32_t clock_ = 0; // animate()'s

// `colors` as the screen shows them: through its tint (a copy, if there is one).
const uint16_t *tinted(Engine screen, const uint16_t *colors, int count)
{
    const Color t = tints[int(screen)];
    if (!t.tints())
        return colors;
    static uint16_t out[256];
    for (int i = 0; i < count && i < 256; i++)
        out[i] = t.tint(colors[i]);
    return out;
}

// A slot's colours as the screen shows them now: turned by its cycles, then tinted.
const uint16_t *shown(Engine screen, const Slot &s)
{
    if (!s.cycles)
        return tinted(screen, s.colors, s.count);
    static uint16_t turned[256];
    std::memcpy(turned, s.colors, size_t(s.count) * sizeof(uint16_t));
    for (int k = 0; k < s.cycleCount; k++)
    {
        const PaletteCycle &c = s.cycles[k];
        if (c.count < 2)
            continue;
        const int step = int(clock_ / (c.ticks ? c.ticks : 1) % c.count);
        for (int i = 0; i < c.count; i++) // entry i shows the colour `step` entries after it
        {
            const int to = c.entries[i] - 1, from = c.entries[(i + step) % c.count] - 1;
            if (to >= 0 && to < s.count && from >= 0 && from < s.count)
                turned[to] = s.colors[from];
        }
    }
    return tinted(screen, turned, s.count);
}

bool sameColours(const Slot &slot, const uint16_t *colors, int count, const PaletteCycle *cycles)
{
    return slot.count == count && slot.cycles == cycles &&
           (slot.colors == colors || std::memcmp(slot.colors, colors, size_t(count) * sizeof(uint16_t)) == 0);
}

} // namespace

namespace sprite_palettes {

uint16_t shared[256];

int acquire(Engine screen, SpriteFormat format, const uint16_t *colors, int count, const PaletteCycle *cycles,
            int cycleCount)
{
    const bool four = format == SpriteFormat::Bpp4;
    DL_ASSERT(count >= 0 && count <= (four ? 15 : 255), "sprite palette: %d colours for %s", count,
              four ? "4bpp (at most 15)" : "8bpp (at most 255)");
    Slot *list = slots[int(screen)][int(format)];
    const int first = four ? 0 : 1; // 8bpp slot 0 is the shared palette
    int free = -1;
    for (int i = first; i < SLOTS; i++)
    {
        if (list[i].users > 0 && !list[i].exclusive && sameColours(list[i], colors, count, cycles))
        {
            list[i].users++;
            return i;
        }
        if (list[i].users == 0 && free < 0)
            free = i;
    }
    DL_ASSERT(free >= 0, "no free %s sprite palette on the %s screen: %d textures with different colours are shown",
              four ? "4bpp" : "8bpp", screenName(screen), SLOTS - first);
    list[free] = {colors, count, 1, false, cycles, cycles ? cycleCount : 0};
    refresh(screen, format, free);
    return free;
}

int acquireExclusive(Engine screen, SpriteFormat format, const uint16_t *colors, int count,
                     const PaletteCycle *cycles, int cycleCount)
{
    Slot *list = slots[int(screen)][int(format)];
    for (int i = format == SpriteFormat::Bpp4 ? 0 : 1; i < SLOTS; i++)
        if (list[i].users == 0)
        {
            list[i] = {colors, count, 1, true, cycles, cycles ? cycleCount : 0};
            refresh(screen, format, i);
            return i;
        }
    return -1;
}

void refresh(Engine screen, SpriteFormat format, int slot)
{
    const Slot &s = slots[int(screen)][int(format)][slot];
    if (format == SpriteFormat::Bpp4)
        platform::setSpritePalette(screen, slot * 16 + 1, shown(screen, s), s.count);
    else
        platform::setSpriteExtPalette(screen, slot, 1, shown(screen, s), s.count);
}

void release(Engine screen, SpriteFormat format, int slot)
{
    Slot &s = slots[int(screen)][int(format)][slot];
    DL_ASSERT(s.users > 0, "sprite palette %d released more often than acquired", slot);
    s.users--;
}

int acquireBackground(Engine screen, const uint16_t *colors, int count, const PaletteCycle *cycles, int cycleCount)
{
    DL_ASSERT(count >= 0 && count <= 255, "background palette: %d colours (at most 255)", count);
    Slot *list = bgSlots[int(screen)];
    int free = -1;
    for (int i = 0; i < SLOTS; i++)
    {
        if (list[i].users > 0 && !list[i].exclusive && sameColours(list[i], colors, count, cycles))
        {
            list[i].users++;
            return i;
        }
        if (list[i].users == 0 && free < 0)
            free = i;
    }
    DL_ASSERT(free >= 0, "no free background palette on the %s screen: %d images with different colours are in use",
              screenName(screen), SLOTS);
    list[free] = {colors, count, 1, false, cycles, cycles ? cycleCount : 0};
    refreshBackground(screen, free);
    return free;
}

int acquireBackgroundExclusive(Engine screen, const uint16_t *colors, int count, const PaletteCycle *cycles,
                               int cycleCount)
{
    Slot *list = bgSlots[int(screen)];
    for (int i = 0; i < SLOTS; i++)
        if (list[i].users == 0)
        {
            list[i] = {colors, count, 1, true, cycles, cycles ? cycleCount : 0};
            refreshBackground(screen, i);
            return i;
        }
    return -1;
}

void refreshBackground(Engine screen, int slot)
{
    const Slot &s = bgSlots[int(screen)][slot];
    platform::setBgExtPalette(screen, slot, 1, shown(screen, s), s.count);
}

void releaseBackground(Engine screen, int slot)
{
    Slot &s = bgSlots[int(screen)][slot];
    DL_ASSERT(s.users > 0, "background palette %d released more often than acquired", slot);
    s.users--;
}

void setScreenTint(Engine screen, Color tint)
{
    if (tints[int(screen)].value == tint.value)
        return;
    tints[int(screen)] = Color(tint.value);
    for (int format = 0; format < 2; format++)
        for (int i = 0; i < SLOTS; i++)
            if (slots[int(screen)][format][i].users > 0)
                refresh(screen, SpriteFormat(format), i);
    for (int i = 0; i < SLOTS; i++)
        if (bgSlots[int(screen)][i].users > 0)
            refreshBackground(screen, i);
    platform::setSpriteExtPalette(screen, SHARED_SLOT, 1, tinted(screen, shared + 1, 255), 255);
}

Color screenTint(Engine screen) { return tints[int(screen)]; }

void animate(uint32_t clock)
{
    clock_ = clock;
    // A slot whose colours turned this frame (one of its cycles stepped) is uploaded again.
    auto stepped = [clock](const Slot &s) {
        for (int k = 0; k < s.cycleCount; k++)
            if (s.cycles[k].count > 1 && clock % (s.cycles[k].ticks ? s.cycles[k].ticks : 1) == 0)
                return true;
        return false;
    };
    for (int e = 0; e < ENGINE_COUNT; e++)
    {
        for (int format = 0; format < 2; format++)
            for (int i = 0; i < SLOTS; i++)
                if (slots[e][format][i].users > 0 && stepped(slots[e][format][i]))
                    refresh(Engine(e), SpriteFormat(format), i);
        for (int i = 0; i < SLOTS; i++)
            if (bgSlots[e][i].users > 0 && stepped(bgSlots[e][i]))
                refreshBackground(Engine(e), i);
    }
}

void setShared(int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        shared[first + i] = colors[i];
    for (Engine screen : {Engine::Main, Engine::Sub})
        platform::setSpriteExtPalette(screen, SHARED_SLOT, first, tinted(screen, colors, count), count);
    textures_3d::sharedPaletteChanged(); // its 3D copy (procedural textures drawn as quads)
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
