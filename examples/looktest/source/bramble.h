// A thicket of brambles (scenes/play.scene.json): it blocks the way (its StaticBody3D) until the wizard's
// fire has played on it for `burnFrames` frames, then it flares up (its one-shot fire and the "burn"
// sound), its picture goes
// and its body is freed. The wizard finds brambles through the "burnable" group (source/wizard_player.h).
// Its body is on its own physics layer (2), which the navigation bake doesn't see: it closes its cells
// in the region at start and opens them once burned, so the walking enemy waits for the fire too.

#pragma once

#include "duality/audio/audio.h"
#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"

/// Brambles that block a way until burned: fire on them for `burnFrames` frames burns them away.
class Bramble : public Node3D
{
    DL_NODE(Bramble, Node3D)

public:
    /// How many frames of fire it takes to burn (60 frames: a second).
    /// @range 1 600 1
    int burnFrames = 45;
    /// The picture, hidden once burned.
    NodeRef<Node3D> look;
    /// The body that blocks the way, freed once burned.
    NodeRef<StaticBody3D> body;
    /// A one-shot fire that flares up as it burns.
    NodeRef<Particles3D> flare;
    /// The navigation region whose cells under the body it closes until burned. None: it closes none.
    NodeRef<NavigationRegion3D> navigation;

    void ready() override
    {
        if (!navigation || !body || !navigation->hasGrid())
            return;
        // The cells under the body's box (it isn't turned), from its lowest corner to its highest.
        const NavigationRegion3D &r = *navigation;
        const Vector3 centre = body->globalPosition();
        const Vector3 half{body->halfSize.x, 0, body->halfSize.z};
        const int lo = navigation->cellAt(centre - half), hi = navigation->cellAt(centre + half);
        const NavigationHeightGrid &g = r.grid(NavigationMode3D::Walk);
        column = g.nodeX(lo), row = g.nodeY(lo);
        columns = g.nodeX(hi) - column + 1, rows = g.nodeY(hi) - row + 1;
        navigation->setBlocked(column, row, columns, rows, true);
    }

    /// Whether it has burned away.
    bool burned() const { return heat >= burnFrames; }

    /// One frame of fire on it.
    void scorch()
    {
        if (burned() || ++heat < burnFrames)
            return;
        if (look)
            look->visible = false;
        if (body)
            body->queueFree();
        if (navigation && columns > 0)
            navigation->setBlocked(column, row, columns, rows, false);
        audio::play("burn");
        if (flare)
        {
            flare->emitting = true;
            flare->restart();
        }
    }

private:
    int heat = 0;
    int column = 0, row = 0, columns = 0, rows = 0; // the cells it closed
};
