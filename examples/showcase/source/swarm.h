// Swarm (scenes/swarm.scene.json, the top screen on the 3D recipe): 2D drawn through 3D
// (docs/learning/3d.html, section 5g). 300 motes circle a turning box, each with a tint, an alpha and a turn
// of its own: as hardware sprites that would take 300 palette copies (there are 16), 300 alphas
// (one per screen, plus bitmap sprites), 300 rotation matrices (there are 32) and 300 of 128 sprites.
// Their drawAs is Auto, so the engine draws them as quads; X forces hardware sprites to compare.
// A flashes them brighter than white (overbright modulate: highlight shading).

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

inline void drawMote(Canvas &c) // a long diamond, 16x16: white in the middle (the tint colours it)
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            const int dx = 2 * x + 1 - 16, dy = 2 * y + 1 - 16; // half pixels from the middle
            const int d = (dx < 0 ? -dx : dx) * 2 + (dy < 0 ? -dy : dy) * 5; // inside below 32
            if (d < 32)
                c.set(x, y, d < 16 ? WHITE : GREY);
        }
}
inline Texture moteTexture = Texture::procedural("mote", 16, 16, drawMote);

// A colour round the hue circle: 0 .. 191.
inline uint16_t hue(int h)
{
    h %= 192;
    const int part = h / 32, f = h % 32; // six parts of 32 steps
    const int up = f, down = 31 - f;
    switch (part)
    {
    case 0: return rgb15(31, up, 0);
    case 1: return rgb15(down, 31, 0);
    case 2: return rgb15(0, 31, up);
    case 3: return rgb15(0, down, 31);
    case 4: return rgb15(up, 0, 31);
    default: return rgb15(31, 0, down);
    }
}

/// 300 tinted, turning, see-through motes around a turning box.
class Swarm : public Node2D
{
    DL_NODE(Swarm, Node2D)

public:
    static constexpr int MOTES = 300;
    static constexpr int RINGS = 5;

    /// The box in the middle (turned here).
    NodeRef<MeshInstance3D> core;

    void ready() override
    {
        setLook(rgb15(1, 1, 5));
        for (Sprite2D &mote : motes_)
        {
            mote.setTexture(&moteTexture);
            addChild(mote);
        }
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        if (input::pressed("swap")) // hardware sprites only, to compare (128 of them, few tints and alphas)
        {
            asSprites_ = !asSprites_;
            for (Sprite2D &mote : motes_)
                mote.drawAs = asSprites_ ? DrawAs::Sprite : DrawAs::Auto;
        }
        if (input::pressed("flash")) // overbright: brighter than the art, fading back
            createTween().tweenMethod<&Swarm::setFlash>(this, 31, 0, 40);
        t_++;
        core->rotation.y = (t_ * 96) & 0x7FFF;
        core->rotation.x = (t_ * 40) & 0x7FFF;
        for (int i = 0; i < MOTES; i++)
        {
            const int ring = i % RINGS;
            const int speed = (ring & 1 ? -1 : 1) * (90 + ring * 25); // binary radians a frame
            const int angle = (i / RINGS) * (32768 / (MOTES / RINGS)) + ring * 1300 + t_ * speed;
            const fx12 radius = 34 + ring * 17 + sinFx((t_ * 200 + i * 900) & 0x7FFF) * 5;
            Sprite2D &mote = motes_[i];
            mote.position = Vector2{128, 96} + Vector2{cosFx(angle & 0x7FFF) * radius,
                                                      sinFx(angle & 0x7FFF) * radius * fx12::fromRaw(3072)};
            mote.rotation = (angle * 2 + i * 500) & 0x7FFF;
            const int pulse = (sinFx((t_ * 300 + i * 2000) & 0x7FFF) * 80).toInt(); // -80 .. 80
            mote.modulate = flash_ ? Color(0x7FFF, uint8_t(170 + pulse), rgb15(flash_, flash_, flash_))
                                   : Color(hue(i * 2 + t_ / 2), uint8_t(170 + pulse));
        }
    }

    /// How much brighter than the art the motes are drawn (0..31: up to twice as bright).
    void setFlash(int level) { flash_ = level; }

private:
    Sprite2D motes_[MOTES];
    int flash_ = 0;
    int t_ = 0;
    bool asSprites_ = false;
};
