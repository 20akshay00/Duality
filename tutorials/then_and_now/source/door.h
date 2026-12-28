#pragma once

#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"

/// The way out.
class Door : public Area2D
{
    DL_NODE(Door, Area2D)

public:
    /// The line of text at the top.
    NodeRef<Label> message;

    /// Says that the level is done (connected to bodyEntered).
    void reached(PhysicsBody2D &) { message->setText("You made it out!"); }
};
