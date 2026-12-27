// A puzzle block (scenes/grid_block.scene.json), copied into the game by the editor (Templates > Crates) and
// then the game's own to change. Instance it in a level seen from above, centred on a cell. It moves by one
// whole cell at a time, and only into a free one, so the player's script tells it about each push, after its
// own move:
//
//     moveAndSlide();
//     for (int i = 0; i < slideCollisionCount(); i++)
//         if (GridBlock *block = slideCollision(i).collider->as<GridBlock>())
//             block->push(-slideCollision(i).normal);

#pragma once

#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/tween.h"

/// Moves by one cell when it is pushed for a moment and the next cell is free.
class GridBlock : public StaticBody2D
{
    DL_NODE(GridBlock, StaticBody2D)

public:
    /// The size of a cell, in pixels.
    /// @range 8 64 8
    int cellSize = 16;
    /// How many frames it takes to the next cell.
    /// @range 1 120 1
    int moveFrames = 16;
    /// How many frames in a row it must be pushed before it moves, so that brushing past does nothing.
    /// @range 1 60 1
    int pushFrames = 10;

    /// Pushes it for this frame, in the direction (up, down, left or right) closest to `towards`.
    void push(Vector2 towards)
    {
        if (moving_)
            return;
        const bool sideways = abs(towards.x) > abs(towards.y);
        const Vector2 way = sideways ? Vector2{towards.x > 0 ? 1 : -1, 0} : Vector2{0, towards.y > 0 ? 1 : -1};
        pushedFor_ = way == way_ ? pushedFor_ + 1 : 1;
        way_ = way;
        pushed_ = true;
        if (pushedFor_ < pushFrames || moveAndCollide(way * cellSize, /*testOnly=*/true))
            return;
        moving_ = true;
        pushedFor_ = 0;
        createTween().tweenProperty(*this, "position", position + way * cellSize, moveFrames)
            .tweenCallback<&GridBlock::arrived>(this);
    }

    /// Whether it is on its way to the next cell.
    bool isMoving() const { return moving_; }

    void process() override
    {
        if (!pushed_)
            pushedFor_ = 0; // let go
        pushed_ = false;
    }

private:
    void arrived() { moving_ = false; }

    Vector2 way_;
    int pushedFor_ = 0;
    bool pushed_ = false, moving_ = false;
};
