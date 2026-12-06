// Tinted palettes (Node2D::modulate): the copies of palettes that tinted sprites and
// layers are drawn with.
//
// Palettes are shared: every sprite of a texture uses the texture's palette slot
// (render/textures/sprite_palettes.h). A tinted one can't change those colours, so it gets a
// copy, tinted, in a slot of its own; sprites with the same palette and the same
// tint share the copy. The renderer asks once per frame and screen for each tinted
// thing it draws (slotFor, between begin and end); copies nobody asked for are freed
// at end(). A tint that changes every frame (a tween) keeps its copy and slot: the
// copy is tinted again in place, so the sprite's palette number (and a layer's map)
// stays the same.
//
// When a screen's slots run out, the thing is drawn untinted and counted (leftOut).

#pragma once

#include "duality/core/color.h"
#include "duality/platform/display_state.h"
#include "duality/render/textures/texture.h" // PaletteCycle

#include <cstdint>

enum class PaletteKind : uint8_t
{
    Sprite4,    // the 16 palettes of 16 colours (4bpp sprites)
    Sprite8,    // the extended sprite palettes (8bpp sprites)
    Background, // the extended background palettes (image layers)
};

class PaletteTints
{
public:
    static constexpr int COPIES = 16; // per screen, of all kinds together

    ~PaletteTints(); // gives the copies' slots back
    void begin(Engine engine);
    // The slot to draw with: `untinted` for a tint that leaves colours as they are, else a
    // tinted copy's of `colors` (entries 1..count; it must stay valid, like a texture's).
    // `cycles`: the palette's animation (render/textures/texture.h), which the copy turns with too.
    int slotFor(Engine engine, PaletteKind kind, const uint16_t *colors, int count, int untinted, Color tint,
                const PaletteCycle *cycles = nullptr, int cycleCount = 0);
    void end(Engine engine); // frees the copies not asked for since begin()

    int used(Engine engine) const;                           // copies in use
    int leftOut(Engine engine) const { return leftOut_[int(engine)]; } // since begin(): drawn untinted

private:
    struct Copy
    {
        const uint16_t *source = nullptr; // nullptr: free
        PaletteKind kind = PaletteKind::Sprite4;
        uint16_t tint = 0x7FFF;           // its rgb15
        int16_t count = 0;
        int8_t slot = -1;
        bool asked = false;               // since begin()
        uint16_t colors[255];
    };
    void tintCopy(Copy &copy, Engine engine, uint16_t tint, bool upload);
    void release(Copy &copy, Engine engine);

    Copy copies_[ENGINE_COUNT][COPIES];
    int leftOut_[ENGINE_COUNT] = {};
};
