// Crates (scenes/crates.scene.json) and Blocks (scenes/blocks.scene.json), both on the top screen and not in the
// hub: pushing (E6). The crates and the blocks are the editor's templates (Templates > Crates), copied into
// source/crate.h and source/grid_block.h.

#pragma once

#include "crate.h"
#include "grid_block.h"
#include "look.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"

inline Texture crateButtonTexture = Texture::procedural("crate_button", 16, 8, [](Canvas &c) {
    for (int x = 1; x < 15; x++)
        for (int y = 5; y < 8; y++)
            c.set(x, y, y == 5 ? WHITE : RED);
});

/// Walks, jumps, and pushes crates.
class Porter : public CharacterBody2D
{
    DL_NODE(Porter, CharacterBody2D)

public:
    void ready() override { setLook(rgb15(3, 3, 6)); }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        velocity.x = input::axis("move_left", "move_right") * fx12(1.5);
        velocity.y += fx12(0.25);
        if (input::pressed("accelerate") && isOnFloor())
            velocity.y = -5;
        moveAndSlide();
    }
};

/// Counts the crates that lie on it.
class CrateButton : public Area2D
{
    DL_NODE(CrateButton, Area2D)

public:
    /// The line at the top.
    NodeRef<Label> report;
    /// How many crates lie on it.
    int crates = 0;

    void ready() override
    {
        bodyEntered.connect<&CrateButton::onEntered>(this);
        bodyExited.connect<&CrateButton::onExited>(this);
    }

private:
    void onEntered(PhysicsBody2D &body) { count(body, 1); }
    void onExited(PhysicsBody2D &body) { count(body, -1); }
    void count(PhysicsBody2D &body, int by)
    {
        if (!body.is<Crate>())
            return;
        crates += by;
        report->format("on the button: %d", crates);
    }
};

/// Walks in all directions and pushes grid blocks.
class BlockPusher : public CharacterBody2D
{
    DL_NODE(BlockPusher, CharacterBody2D)

public:
    void ready() override { setLook(rgb15(4, 6, 5)); }

    void process() override
    {
        if (input::pressed("back"))
        {
            backToHub();
            return;
        }
        velocity = input::vector("move_left", "move_right", "move_up", "move_down");
        moveAndSlide();
        for (int i = 0; i < slideCollisionCount(); i++)
            if (GridBlock *block = slideCollision(i).collider->as<GridBlock>())
                block->push(-slideCollision(i).normal);
    }
};
