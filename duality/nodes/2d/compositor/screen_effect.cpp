#include "duality/nodes/2d/compositor/screen_effect.h"

#include "duality/core/assert.h"
#include "duality/nodes/2d/compositor/screen_environment.h"

DL_TYPE(ScreenEffect);

void ScreenEffect::engineEnterTree()
{
    DL_ASSERT(parent() && parent()->as<ScreenEnvironment>(),
              "'%s': a screen effect changes its ScreenEnvironment's screens: make it that node's child (for one "
              "layer: a LayerEffect under its Background2D, TileMapLayer or Label)",
              name());
    Node2D::engineEnterTree();
}
