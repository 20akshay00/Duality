// The creatures (course chapter 6, site/onboarding/colour.md): one 16-colour image shown as drawn,
// in a red and a blue team's tint (two of each: sprites with the same image and tint share one
// tinted copy of the palette), and as a second image whose import settings cycle its belly's
// colours (art/creature_glow.import.json). The sprites are in the scene file.
//
// A: Red1 flashes darker and back with a tween. While its tint differs from Red2's it needs a copy
// of its own, so only it changes.
// Up / Down: one creature more or fewer in a tint of its own. Each new tint takes one of the top
// screen's 16 palettes for 16-colour sprites; when they're gone, new ones are drawn untinted.
//
// The bottom screen (source/palette_report.h) counts the palettes.

#pragma once

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/tween.h"
#include "duality/render/textures/texture.h"

// How many extra creatures are shown, for the report on the other screen.
inline int extraCreatures = 0;

/// The scene's root: flashes Red1 and adds creatures in new tints.
class Creatures : public Node2D
{
    DL_NODE(Creatures, Node2D)

public:
    static constexpr int MAX_EXTRA = 20;

    void ready() override
    {
        render::setBackdrop(rgb15(3, 3, 6));
        red_ = getNode<Sprite2D>("Red1");
        Texture *creature = Texture::find("creature");
        for (int i = 0; i < MAX_EXTRA; i++)
        {
            Sprite2D &s = extra_[i];
            s.setTexture(creature);
            s.position = Vector2{24 + (i % 10) * 23, 116 + (i / 10) * 28};
            s.modulate = tintOf(i);
            s.visible = false;
            addChild(s);
        }
    }

    void process() override
    {
        if (input::pressed("flash"))
        {
            Tween &t = createTween();
            t.tweenProperty(*red_, "modulate", Color::rgb(12, 3, 2), 6);
            t.tweenProperty(*red_, "modulate", RED, 6);
        }
        if (input::pressed("more") && extraCreatures < MAX_EXTRA)
            extra_[extraCreatures++].visible = true;
        if (input::pressed("fewer") && extraCreatures > 0)
            extra_[--extraCreatures].visible = false;
    }

private:
    // The scene file's red, #ff7060, in the DS's 0-31 levels.
    static constexpr Color RED = Color::rgb(31, 14, 12);

    // Twenty different tints, none of them the teams'.
    static Color tintOf(int i)
    {
        static constexpr uint8_t LEVELS[20][3] = {
            {31, 31, 8}, {8, 31, 8}, {8, 31, 31}, {31, 8, 31}, {31, 20, 8}, {20, 8, 31}, {8, 20, 31},
            {31, 31, 20}, {20, 31, 8}, {31, 8, 20}, {16, 16, 16}, {31, 24, 24}, {24, 31, 24}, {24, 24, 31},
            {8, 16, 8}, {16, 8, 8}, {8, 8, 16}, {31, 16, 31}, {16, 31, 31}, {24, 16, 8}};
        return Color::rgb(LEVELS[i][0], LEVELS[i][1], LEVELS[i][2]);
    }

    Sprite2D *red_ = nullptr;
    Sprite2D extra_[MAX_EXTRA];
};
