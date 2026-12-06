#include "duality/render/2d/palette_tints.h"

#include "duality/render/textures/sprite_palettes.h"

PaletteTints::~PaletteTints()
{
    for (int e = 0; e < ENGINE_COUNT; e++)
        for (Copy &c : copies_[e])
            if (c.source)
                release(c, Engine(e));
}

void PaletteTints::begin(Engine engine)
{
    for (Copy &c : copies_[int(engine)])
        c.asked = false;
    leftOut_[int(engine)] = 0;
}

int PaletteTints::slotFor(Engine engine, PaletteKind kind, const uint16_t *colors, int count, int untinted,
                          Color tint, const PaletteCycle *cycles, int cycleCount)
{
    if (!tint.tints() || !colors || count <= 0)
        return untinted;
    const uint16_t rgb = uint16_t(tint.value & 0x7FFF);
    Copy *list = copies_[int(engine)];
    // The same palette and tint: share it.
    for (int i = 0; i < COPIES; i++)
        if (list[i].source == colors && list[i].kind == kind && list[i].tint == rgb)
        {
            list[i].asked = true;
            return list[i].slot;
        }
    // A copy of this palette nobody asked for yet this frame (a tint that's being tweened):
    // tint it again where it is.
    for (int i = 0; i < COPIES; i++)
        if (list[i].source == colors && list[i].kind == kind && !list[i].asked)
        {
            tintCopy(list[i], engine, rgb, true);
            list[i].asked = true;
            return list[i].slot;
        }
    // A new copy, in a slot of its own.
    for (int i = 0; i < COPIES; i++)
    {
        Copy &c = list[i];
        if (c.source)
            continue;
        c.source = colors;
        c.kind = kind;
        c.count = int16_t(count < 255 ? count : 255);
        tintCopy(c, engine, rgb, false);
        c.slot = int8_t(kind == PaletteKind::Background
                            ? sprite_palettes::acquireBackgroundExclusive(engine, c.colors, c.count, cycles, cycleCount)
                            : sprite_palettes::acquireExclusive(
                                  engine, kind == PaletteKind::Sprite4 ? SpriteFormat::Bpp4 : SpriteFormat::Bpp8,
                                  c.colors, c.count, cycles, cycleCount));
        if (c.slot < 0)
            break; // the screen's slots are full
        c.asked = true;
        return c.slot;
    }
    for (int i = 0; i < COPIES; i++)
        if (list[i].source && list[i].slot < 0)
            list[i] = Copy{};
    leftOut_[int(engine)]++;
    return untinted;
}

void PaletteTints::end(Engine engine)
{
    for (Copy &c : copies_[int(engine)])
        if (c.source && !c.asked)
            release(c, engine);
}

int PaletteTints::used(Engine engine) const
{
    int n = 0;
    for (const Copy &c : copies_[int(engine)])
        n += c.source != nullptr;
    return n;
}

void PaletteTints::tintCopy(Copy &copy, Engine engine, uint16_t tint, bool upload)
{
    copy.tint = tint;
    const Color t(tint);
    for (int i = 0; i < copy.count; i++)
        copy.colors[i] = t.tint(copy.source[i]);
    if (!upload)
        return;
    if (copy.kind == PaletteKind::Background)
        sprite_palettes::refreshBackground(engine, copy.slot);
    else
        sprite_palettes::refresh(engine, copy.kind == PaletteKind::Sprite4 ? SpriteFormat::Bpp4 : SpriteFormat::Bpp8,
                                 copy.slot);
}

void PaletteTints::release(Copy &copy, Engine engine)
{
    if (copy.kind == PaletteKind::Background)
        sprite_palettes::releaseBackground(engine, copy.slot);
    else
        sprite_palettes::release(engine, copy.kind == PaletteKind::Sprite4 ? SpriteFormat::Bpp4 : SpriteFormat::Bpp8,
                                 copy.slot);
    copy = Copy{};
}
