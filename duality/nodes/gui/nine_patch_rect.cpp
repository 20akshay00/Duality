#include "duality/nodes/gui/nine_patch_rect.h"

#include "duality/core/assert.h"

DL_TYPE(NinePatchRect,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_ACCESSOR(screens, screens, setScreens));

void NinePatchRect::setTexture(Texture *texture)
{
    DL_ASSERT(!texture || texture->ninePatch(), "NinePatchRect '%s': texture '%s' has no nine-patch margins "
              "(its import settings: \"ninePatch\": [left, top, right, bottom])", name(), texture->name());
    image_.setTexture(texture, isInsideTree(), name());
}

int NinePatchRect::drawnWidth() const
{
    const NinePatchData *patch = texture() ? texture()->ninePatch() : nullptr;
    return patch ? nine_patch::drawnSide(size.x.roundToInt(), patch->left, patch->right) : 0;
}

int NinePatchRect::drawnHeight() const
{
    const NinePatchData *patch = texture() ? texture()->ninePatch() : nullptr;
    return patch ? nine_patch::drawnSide(size.y.roundToInt(), patch->top, patch->bottom) : 0;
}

void NinePatchRect::engineEnterTree()
{
    Control::engineEnterTree();
    image_.acquire(name());
}

void NinePatchRect::engineExitTree()
{
    image_.release();
    Control::engineExitTree();
}
