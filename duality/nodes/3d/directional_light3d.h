// DirectionalLight3D: light from far away, all rays parallel (the sun), shining along the node's
// forward axis (-z), docs/3d.html, section 5h.
//
// The DS has four light slots per frame. The 3D renderer (nodes/tree/renderer_3d.cpp) gives them
// to the first four visible DirectionalLight3Ds in tree order; a fifth is left out (no warning
// yet: the configuration warnings see one node at a time). Each mesh is lit by the lights whose lightCullMask shares a bit
// with its `layers` (POLYGON_ATTR's four light bits).
//
// The light's direction is turned into the camera's view on the CPU each frame and sent with the
// identity matrix, so it stays fixed in the world as the camera moves. Light colours are 5 bits a
// channel; lightEnergy scales the colour (up to 1: the hardware can't brighten past it).

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/3d/node3d.h"

/// Light from far away with parallel rays, like the sun, shining along the node's forward (-z) axis.
///
/// Turn the node to aim it; its position doesn't matter. Up to 4 lights per screen: more are left out.
class DirectionalLight3D : public Node3D
{
    DL_NODE(DirectionalLight3D, Node3D)

public:
    static constexpr int MAX_LIGHTS = 4; // the DS's light slots

    /// The light's colour.
    Color lightColor = Color::white();
    /// How bright the light is: its colour times this, 0 (off) to 1 (full).
    /// @range 0 1
    fx12 lightEnergy = 1;
    /// Which meshes it lights: those whose `layers` share a bit with this (all: -1).
    int lightCullMask = -1;

    // The colour sent to the hardware: lightColor scaled by lightEnergy (clamped to 0..1).
    uint16_t hardwareColor() const;
    // Where its light travels, in the world (a unit vector: its -z axis).
    Vector3 direction() const;
};
