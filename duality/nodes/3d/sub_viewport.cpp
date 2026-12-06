#include "duality/nodes/3d/sub_viewport.h"

#include "duality/nodes/3d/camera3d.h"

DL_TYPE(SubViewport,
        DL_FIELD(updateMode));

void SubViewport::pictureDrawn()
{
    if (updateMode == ViewportUpdateMode::Once)
        updateMode = ViewportUpdateMode::Disabled;
}

const Camera3D *SubViewport::camera() const
{
    for (const Node &child : children())
        if (const Camera3D *c = child.as<Camera3D>())
            return c;
    return nullptr;
}
