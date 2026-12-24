// Quarry (scenes/quarry.scene.json, the top screen; not in the hub: `run pc quarry`, `build
// START_SCENE=quarry`): asking the physics what is where (E4). The map (make_quarry_map.py) has spikes
// and water whose shapes are marked `area` in Tiled: they block nothing, and the miner's Area2D is told
// when it touches them. The slimes look for the ledge ahead with a ShapeCast2D. The miner's bomb finds the
// slimes around it with bodiesInCircle.

#pragma once

#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/shape_cast2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/timer.h"
#include "duality/nodes/tree/tween.h"

#include <algorithm>
#include <cstring>

inline constexpr int QUARRY_SLIMES = 2; // the physics layer the slimes are on (a bit)

inline Texture quarrySlimeTexture = Texture::procedural("quarry_slime", 16, 16, [](Canvas &c) {
    for (int y = 6; y < 16; y++) // a dome with a flat foot, eyes ahead
        for (int x = 1; x < 15; x++)
            if (y > 11 || inDisc(x, y, 16, 24, 13))
                c.set(x, y, y < 8 ? WHITE : CYAN);
    c.set(9, 10, INK);
    c.set(12, 10, INK);
});
inline Texture quarryBombTexture = Texture::procedural("quarry_bomb", 8, 8, [](Canvas &c) {
    for (int y = 1; y < 8; y++)
        for (int x = 0; x < 7; x++)
            if (inDisc(x, y, 7, 9, 6))
                c.set(x, y, INK);
    c.set(2, 3, WHITE);
    c.set(5, 1, ORANGE);
    c.set(6, 0, GOLD);
});
inline Texture quarryBlastTexture = Texture::procedural("quarry_blast", 64, 64, [](Canvas &c) {
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
            if (inDisc(x, y, 64, 64, 63))
                c.set(x, y, inDisc(x, y, 64, 64, 36) ? WHITE : inDisc(x, y, 64, 64, 52) ? GOLD : ORANGE);
});

/// A slime walking back and forth on its platform, turning at each end.
class QuarrySlime : public CharacterBody2D
{
    DL_NODE(QuarrySlime, CharacterBody2D)

public:
    /// Walking speed, in pixels per frame.
    fx12 walkSpeed = 0.5;
    /// Looks for ground ahead: a box as wide as the slime's front half, cast down. The grate's 4-pixel slots
    /// would swallow a ray, and the slime would turn at each one.
    NodeRef<ShapeCast2D> ledge;
    /// Its picture, turned to face where it walks.
    NodeRef<Sprite2D> picture;

    void process() override
    {
        if (isOnFloor() && (!ledge->isColliding() || isOnWall()))
        {
            walkSpeed = -walkSpeed;
            ledge->position.x = -ledge->position.x;
            ledge->forceShapecastUpdate(); // from its new side, for the next frame's question
            picture->scale.x = walkSpeed < 0 ? -1 : 1;
        }
        velocity = {walkSpeed, velocity.y + fx12(0.25)};
        moveAndSlide();
    }
};

/// The quarry's miner: walks and jumps, is thrown back by spikes, sinks slowly in water, and lays a bomb.
class QuarryMiner : public CharacterBody2D
{
    DL_NODE(QuarryMiner, CharacterBody2D)

public:
    /// What touches the spikes and the water.
    NodeRef<Area2D> hitbox;
    /// The bomb, hidden until it is laid.
    NodeRef<Sprite2D> bomb;
    /// The bomb's fuse.
    NodeRef<Timer> fuse;
    /// The flash where the bomb went off.
    NodeRef<Sprite2D> blast;
    /// The line of counts at the top.
    NodeRef<Label> report;
    /// How far the blast reaches, in pixels.
    /// @range 8 128 1
    fx12 blastRadius = 56;

    /// How many times the spikes hurt the miner.
    int hurts = 0;
    /// Whether the miner is in water.
    bool swimming = false;
    /// How many slimes the bombs have caught.
    int caught = 0;

    void ready() override
    {
        setLook(rgb15(3, 3, 6));
        showCounts();
    }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        velocity.x = input::axis("move_left", "move_right") * (swimming ? fx12(0.75) : fx12(1.5));
        velocity.y = std::min(velocity.y + fx12(0.25), swimming ? fx12(0.5) : fx12(5));
        if (input::pressed("accelerate") && (isOnFloor() || swimming))
            velocity.y = -5;
        moveAndSlide();
        if (input::pressed("brake") && fuse->isStopped())
        {
            bomb->position = position + Vector2{0, 4};
            bomb->visible = true;
            fuse->start();
        }
    }

    /// The hitbox touched spikes or water: the tile's "kind", set in Tiled, says which.
    void onTilesEntered(TileMapLayer &layer)
    {
        MapCell cells[6];
        const int count = std::min(hitbox->tilesTouched(layer, cells, 6), 6);
        for (int i = 0; i < count; i++)
        {
            const char *kind = layer.cellTileData(cells[i]).customString("kind");
            if (std::strcmp(kind, "water") == 0)
                swimming = true;
            else if (std::strcmp(kind, "spikes") == 0)
            {
                velocity.y = -4;
                hurts++;
                modulate = Color::rgb(31, 8, 8);
                createTween().tweenProperty(*this, "modulate", Color::white(), 30);
                break; // one hurt, however many spikes
            }
        }
        showCounts();
    }

    /// The hitbox left the last of them.
    void onTilesExited(TileMapLayer &)
    {
        swimming = false;
        showCounts();
    }

    /// The fuse burnt down: catches every slime around the bomb.
    void explode(Timer &)
    {
        PhysicsBody2D *near[8];
        const int count = std::min(tree()->physics().bodiesInCircle(bomb->position, blastRadius, QUARRY_SLIMES, near, 8), 8);
        for (int i = 0; i < count; i++)
            near[i]->queueFree();
        caught += count;
        bomb->visible = false;
        blast->position = bomb->position;
        blast->visible = true;
        blast->scale = {0.25, 0.25};
        const fx12 full = blastRadius / 32; // the picture's radius is 32 pixels
        Tween &flash = createTween();
        flash.tweenProperty(*blast, "scale", Vector2{full, full}, 10);
        flash.tweenProperty(*blast, "visible", false, 4);
        showCounts();
    }

private:
    void showCounts() { report->format("hurt %d  caught %d%s", hurts, caught, swimming ? "  swimming" : ""); }
};
