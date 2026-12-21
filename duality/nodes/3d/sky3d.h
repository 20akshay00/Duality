// Sky3D: the meshes under it are the sky. The 3D renderer (nodes/servers/renderer_3d.cpp) draws them before
// everything else, moved so the node's origin sits on the camera, with a projection that puts every
// pixel at the back of the depth range (Projection::atTheBack). Opaque polygons always write depth on
// the DS (POLYGON_ATTR bit 11 lets only translucent ones skip it), so "behind everything" has to come
// from the depth itself, not from drawing without it.

#pragma once

#include "duality/nodes/3d/node3d.h"

/// A sky around the camera: the meshes under it look infinitely far away.
///
/// Put the sky's model (a dome with a panorama on its inside) under it. Wherever the camera goes, the
/// node's origin is drawn where the camera is, so the sky never comes nearer or slides; turning the
/// camera shows other parts of it. Turning the Sky3D turns the sky (drifting clouds). The meshes' size
/// doesn't matter: they are drawn behind every other 3D thing, so a dome needn't fit inside the camera's
/// `zFar`. With the environment's `wBuffer` on, keep them at least 1 metre from the node's origin.
///
///     { "name": "Sky", "type": "Sky3D", "parent": "." },
///     { "name": "Dome", "instance": "sky", "parent": "Sky" }
///
/// Only its MeshInstance3Ds are drawn, in tree order, never culled; fog reaches them at full strength,
/// so give the sky's materials `"fog": false`. One per screen: the 3D shows the last Sky3D in the scene.
class Sky3D : public Node3D
{
    DL_NODE(Sky3D, Node3D)
};
