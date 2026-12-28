#include "duality/nodes/2d/canvas/background2d.h"

#include "duality/core/assert.h"

#include <initializer_list>

DL_TYPE(Background2D,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(layer),
        DL_FIELD(repeat));

void Background2D::setTexture(Texture *texture)
{
    if (texture == texture_)
        return;
    DL_ASSERT(!texture || texture->isBackground() || texture->isBitmap() || texture->isDirectColor(),
              "'%s': texture '%s' is a sprite image (64x64 or smaller); a Background2D needs one larger than "
              "64x64 (or a bitmap: a canvas, or art with too many tiles for a tiled layer)",
              name(), texture->name());
    releaseTexture();
    texture_ = texture;
    if (isInsideTree())
        acquireTexture();
}

void Background2D::setScreens(Screens screens)
{
    if (screens == screens_)
        return;
    releaseTexture();
    screens_ = screens;
    if (isInsideTree())
        acquireTexture();
}

void Background2D::acquireTexture()
{
    if (acquired_ || !texture_)
        return;
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            texture_->acquire(screen);
    acquired_ = true;
}

void Background2D::releaseTexture()
{
    if (!acquired_)
        return;
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            texture_->release(screen);
    acquired_ = false;
}
