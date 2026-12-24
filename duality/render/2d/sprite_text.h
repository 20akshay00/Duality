// SpriteText: a short text drawn into one hardware sprite, for text that moves with the world
// (WorldLabel2D). The text layer (render/text/label_text.h) redraws a label whenever it moves within an 8x8
// cell; here the text is drawn once into sprite tiles, and moving the sprite is free.
//
// The picture is a 4bpp texture of the smallest hardware size that holds the text, at most 64x32. Its tiles
// stay in RAM too, because the bitmap and quad copies of a see-through or tinted sprite are made from them:
// in a pool all SpriteTexts share (DL_WORLD_LABEL_KB), not in the node, whose scene memory is scarce. Its palette is a pair of colours shared by every SpriteText with the
// same pair, so it takes one of the screen's 16 sprite palettes per pair.
#pragma once

#include "duality/render/text/label_text.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

class SpriteText
{
public:
    static constexpr int MAX_WIDTH = 64, MAX_HEIGHT = 32;

    SpriteText();
    ~SpriteText() { release(); }
    SpriteText(const SpriteText &) = delete;
    SpriteText &operator=(const SpriteText &) = delete;

    // The picture of `box`'s text (its x, y and visible are the caller's), uploaded to `screens`; nullptr
    // if there is nothing to show. Drawn again if `changed` (the text or font), or if the width or
    // alignment did.
    const Texture *update(const label_text::TextBox &box, bool changed, Screens screens);
    // Gives the sprite memory, the palette and the picture back; the next update() draws it again.
    void release();

    // From the text's position to the picture's centre: the position is the text's middle in height, and
    // its left end, middle or right end along it (align).
    int centreX() const { return centreX_; }
    int centreY() const { return centreY_; }

private:
    void draw(const label_text::TextBox &box, const Font &font);
    void releaseTexture(); // the sprite memory and the palette only

    int16_t firstBlock_ = -1; // the picture's in the pool (sprite_text.cpp); -1: none
    TextureData data_;
    Texture texture_;
    int8_t colourPair_ = -1; // into the table in sprite_text.cpp; -1: none held
    Screens heldScreens_ = Screens::Top; // while colourPair_ >= 0
    bool empty_ = true, cutLogged_ = false;
    Align laidAlign_ = Align::Left;
    int16_t laidWidth_ = -1; // -1: not drawn yet
    int16_t centreX_ = 0, centreY_ = 0;
};
