// Bitmap sprites: the hardware's sprites with a colour per pixel (SpriteFormat::Bitmap),
// which carry their own alpha. A screen blends every translucent palette sprite at one
// level (BLDALPHA); a bitmap sprite blends at its own. So when see-through sprites on a
// screen differ in alpha (Node2D::modulate), the renderer draws those at another level
// than the screen's as bitmap sprites.
//
// The pixels are made here from the texture's frame and palette (tinted: a bitmap has
// no palette to tint), into a run of the screen's sprite VRAM of their own: 2 bytes a
// pixel, 2x an 8bpp texture's, 4x a 4bpp one's. The renderer asks once per frame and
// screen for each (frameFor, between begin and end); the runs nobody asked for are
// freed at end(). A sprite whose frame or tint changes keeps its run: the pixels are
// made again in place.

#pragma once

#include "duality/core/color.h"
#include "duality/platform/display_state.h"

class Texture;

class BitmapSprites
{
public:
    static constexpr int COPIES = 32; // per screen

    ~BitmapSprites(); // gives the runs back
    void begin(Engine engine);
    // The run holding `texture`'s frame `frame` tinted by `tint`, as a bitmap; invalid if
    // the screen's sprite VRAM has no room (or COPIES are in use).
    TileHandle frameFor(Engine engine, const Texture &texture, int frame, Color tint);
    void end(Engine engine);

    int used(Engine engine) const; // bitmap sprites' runs in use

private:
    struct Copy
    {
        const Texture *texture = nullptr; // nullptr: free
        uint32_t version = 0; // Texture::pixelsVersion it was made from
        int16_t frame = 0;
        uint16_t tint = 0x7FFF;
        TileHandle tiles;
        bool asked = false;
    };
    static void makePixels(const Texture &texture, int frame, uint16_t tint, uint8_t *out);
    void remake(Copy &copy, Engine engine, int frame, uint16_t tint);

    Copy copies_[ENGINE_COUNT][COPIES];
    uint32_t recipeGeneration_[ENGINE_COUNT] = {}; // the VRAM recipe's last seen (screen_plan::recipeGeneration)
};
