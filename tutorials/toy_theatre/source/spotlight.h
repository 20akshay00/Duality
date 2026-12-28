#pragma once

#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"

/// The end of the play.
class Spotlight : public Area2D
{
    DL_NODE(Spotlight, Area2D)

public:
    /// The line of text at the top.
    NodeRef<Label> message;

    /// Ends the play (connected to bodyEntered).
    void reached(PhysicsBody2D &) { message->setText("The end. Bravo!"); }
};
