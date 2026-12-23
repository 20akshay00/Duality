#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// The basket on the bottom screen: moved with the D-pad or dragged with the stylus.
class Basket : public Area2D
{
    DL_NODE(Basket, Area2D)

public:
    /// How fast the D-pad moves it, in pixels per frame.
    fx12 speed = 3;
    /// The picture, squashed for a moment on each catch.
    NodeRef<Sprite2D> sprite;

    void process() override
    {
        if (input::held("left"))
            position.x -= speed;
        if (input::held("right"))
            position.x += speed;
        const input::Touch &touch = input::touch();
        if (touch.held)
            position.x = touch.x; // the stylus is only ever on the bottom screen

        // Keep the whole basket on screen: it is 32 pixels wide.
        if (position.x < 16)
            position.x = 16;
        if (position.x > 240)
            position.x = 240;
    }

    /// Squashes the picture flat and lets it spring back.
    void bounce()
    {
        sprite->scale = {1.25_fx, 0.75_fx};
        createTween().tweenProperty(*sprite, "scale", Vector2{1, 1}, 15).setTrans(Trans::Back).setEase(Ease::Out);
    }
};
