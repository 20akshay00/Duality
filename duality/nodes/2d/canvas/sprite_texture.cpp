#include "duality/nodes/2d/canvas/sprite_texture.h"

#include "duality/core/assert.h"

#include <initializer_list>

void SpriteTexture::setTexture(Texture *texture, bool inTree, const char *owner)
{
    if (texture == texture_)
        return;
    release();
    texture_ = texture;
    if (inTree)
        acquire(owner);
}

void SpriteTexture::setScreens(Screens screens, bool inTree, const char *owner)
{
    if (screens == screens_)
        return;
    release();
    screens_ = screens;
    if (inTree)
        acquire(owner);
}

void SpriteTexture::acquire(const char *owner)
{
    if (acquired_ || !texture_)
        return;
    DL_ASSERT(!texture_->isBackground(), "'%s': texture '%s' is %dx%d, larger than a sprite", owner, texture_->name(),
              texture_->width(), texture_->height());
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            texture_->acquire(screen);
    acquired_ = true;
}

void SpriteTexture::release()
{
    if (!acquired_)
        return;
    for (Engine screen : {Engine::Main, Engine::Sub})
        if (includes(screens_, screen))
            texture_->release(screen);
    acquired_ = false;
}
