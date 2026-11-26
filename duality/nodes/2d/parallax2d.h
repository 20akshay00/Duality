// Parallax2D: its descendants scroll at scrollScale times the camera's scroll
// (camera2d.h): 0.5 is half as fast, far away; 0 doesn't scroll at all
// (docs/tilemaps.html, section 3).

#pragma once

#include "duality/nodes/2d/node2d.h"

class Parallax2D : public Node2D
{
    DL_NODE(Parallax2D, Node2D)

public:
    Vector2 scrollScale{1, 1};
};
