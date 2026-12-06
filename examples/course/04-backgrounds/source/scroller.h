// The top screen's camera carrier (course chapter 4): Left and Right move it along the 2048-pixel
// tile map, and the Camera2D under it follows. Moving costs two scroll registers a frame; when the
// view crosses into a new column of tiles, duality also copies that part of the map into the
// layer's hardware map.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/node2d.h"

/// Moves sideways while Left or Right is held, within the map.
class Scroller : public Node2D
{
    DL_NODE(Scroller, Node2D)

public:
    /// Pixels a frame while a button is held.
    int speed = 3;
    /// How far right it may go, in pixels.
    int mapWidth = 2048;

    void process() override
    {
        int x = position.x.floorToInt();
        if (input::held("scroll_right"))
            x += speed;
        if (input::held("scroll_left"))
            x -= speed;
        position.x = fx12(x < 128 ? 128 : x > mapWidth - 128 ? mapWidth - 128 : x);
    }
};
