#include "duality/scene/sprite2d.h"

#include <initializer_list>

// Texture and screens go through their setters, which keep the VRAM reference counts right.
DL_TYPE(Sprite2D,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(z),
        DL_FIELD(frame));

void Sprite2D::setTexture(Texture *texture)
{
    if (texture == texture_)
        return;
    releaseTexture();
    texture_ = texture;
    if (isInsideTree())
        acquireTexture();
}

void Sprite2D::setScreens(Screens screens)
{
    if (screens == screens_)
        return;
    releaseTexture();
    screens_ = screens;
    if (isInsideTree())
        acquireTexture();
}

void Sprite2D::acquireTexture()
{
    if (acquired_ || !texture_)
        return;
    for (Screen screen : {Screen::Top, Screen::Bottom})
        if (includes(screens_, screen))
            texture_->acquire(screen);
    acquired_ = true;
}

void Sprite2D::releaseTexture()
{
    if (!acquired_)
        return;
    for (Screen screen : {Screen::Top, Screen::Bottom})
        if (includes(screens_, screen))
            texture_->release(screen);
    acquired_ = false;
}
