// The crowd (scenes/crowd.scene.json): the level with a swarm of moths round the walker, for measuring a
// busy 2D frame on the DS (replays/crowd_run.txt). Each moth is an Area2D with a sprite, flying a loop of
// its own round the walker; moths detect the walker and each other, so the overlap pass has work every
// frame. A label counts the overlaps and changes every frame.

#pragma once

#include "bat.h"
#include "colours.h"
#include "walker.h"

#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/servers/renderer.h"

#include <cstdio>
#include <iterator>

/// A moth of the crowd: an area that detects the walker and the other moths, with a sprite.
class Moth : public Area2D
{
    DL_NODE(Moth, Area2D)

public:
    /// Overlaps it has now: bodies and areas that entered and have not left.
    int touching = 0;

    void ready() override
    {
        shape = CollisionShape::Circle;
        radius = 6;
        layer = 2;
        mask = 1 | 2; // the walker (layer 1) and the other moths
        sprite_.setTexture(&batTexture);
        sprite_.setScreens(Screens::Both);
        sprite_.zIndex = 2;
        addChild(sprite_);
        bodyEntered.connect<&Moth::entered>(this);
        bodyExited.connect<&Moth::exited>(this);
        areaEntered.connect<&Moth::areaIn>(this);
        areaExited.connect<&Moth::areaOut>(this);
    }

private:
    void entered(PhysicsBody2D &) { touching++; }
    void exited(PhysicsBody2D &) { touching--; }
    void areaIn(Area2D &) { touching++; }
    void areaOut(Area2D &) { touching--; }

    Sprite2D sprite_;
};

/// The crowd's root: moves the moths round the walker each frame and shows their overlaps on a label.
class Crowd : public Node2D
{
    DL_NODE(Crowd, Node2D)

public:
    /// How many moths fly.
    static constexpr int MOTHS = 12;

    /// The player the moths circle.
    NodeRef<Walker> walker; // "Level/Objects/Walker"
    /// The line that counts the overlaps.
    NodeRef<Label> count;   // "Hud/Count"

    void ready() override
    {
        render::setPalette(1, PALETTE, int(std::size(PALETTE))); // as World does
        render::setBackdrop(rgb15(17, 24, 31));
        for (Moth &moth : moths_)
            addChild(moth);
    }

    void process() override
    {
        t_++;
        const Vector2 centre = walker->globalPosition();
        int touching = 0;
        for (int i = 0; i < MOTHS; i++)
        {
            // A loop per moth: its own speed, width and height; half of them turn the other way.
            const int speed = (i & 1 ? -1 : 1) * (150 + (i % 7) * 40); // binary radians a frame
            const int angle = i * (32768 / MOTHS) + t_ * speed;
            const fx12 width = 24 + (i % 5) * 14, height = 16 + (i % 3) * 12;
            Moth &moth = moths_[i];
            moth.position = centre + Vector2{cosFx(angle & 0x7FFF) * width, sinFx((angle * 2) & 0x7FFF) * height};
            touching += moth.touching;
        }
        char text[48];
        std::snprintf(text, sizeof text, "frame %d  overlaps %d", t_, touching);
        count->setText(text);
    }

private:
    Moth moths_[MOTHS];
    int t_ = 0;
};
