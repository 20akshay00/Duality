// The radar (scenes/radar.scene.json, the bottom screen): the whole track turned and scaled
// around the car so the car always points up (a Background2D under a turning, scaling pivot:
// a rotation layer), seen through a round window (ScreenWindow, Ellipse): outside it the
// track layer doesn't show. Its car is the drift scene's (track.h): two scenes, one car.

#pragma once

#include "look.h"
#include "track.h"

#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/object/node_ref.h"

/// The radar: keeps the map under the car, the car's heading up.
class Radar : public Node2D
{
    DL_NODE(Radar, Node2D)

public:
    /// The pivot at the radar's middle: it turns and scales the map.
    NodeRef<Node2D> pivot;
    /// The map, the pivot's child.
    NodeRef<Background2D> map;
    /// The speed readout.
    NodeRef<Label> speed;

    void ready() override { setLook(rgb15(1, 3, 2)); }

    void process() override
    {
        pivot->rotation = (32768 - carHeading) & 0x7FFF; // the heading points up
        // Zoom out as the car speeds up.
        const fx12 zoom = fx12::fromRaw(2400) - carSpeed * fx12::fromRaw(180);
        pivot->scale = {zoom, zoom};
        map->position = -carPosition; // the car at the pivot
        if ((frame_++ & 7) == 0)
            speed->format("%d km/h", (carSpeed * 40).toInt());
    }

private:
    int frame_ = 0;
};
