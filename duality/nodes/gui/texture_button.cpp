#include "duality/nodes/gui/texture_button.h"

#include "duality/core/assert.h"
#include "duality/core/input/input.h"

#include <initializer_list>

DL_TYPE(TextureButton,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(frameNormal),
        DL_FIELD(framePressed),
        DL_FIELD(frameFocused),
        DL_FIELD(frameDisabled));

void TextureButton::setTexture(Texture *texture)
{
    if (texture == texture_)
        return;
    releaseTexture();
    texture_ = texture;
    if (isInsideTree())
        acquireTexture();
}

void TextureButton::setScreens(Screens screens)
{
    if (screens == screens_)
        return;
    releaseTexture();
    screens_ = screens;
    if (isInsideTree())
        acquireTexture();
}

int TextureButton::shownFrame() const
{
    int f = frameNormal;
    if (disabled)
        f = frameDisabled;
    else if (stylusInside_ || (hasFocus() && input::held("ui_accept")))
        f = framePressed;
    else if (hasFocus())
        f = frameFocused;
    return texture_ && f >= 0 && f < texture_->frameCount() ? f : 0;
}

void TextureButton::engineEnterTree()
{
    Button::engineEnterTree();
    if (texture_ && size == Vector2{0, 0})
        size = {texture_->width(), texture_->height()}; // the box: the image
    acquireTexture();
}

void TextureButton::engineExitTree()
{
    releaseTexture();
    stylusInside_ = false;
    Button::engineExitTree();
}

void TextureButton::engineTouchReleased(Vector2 at, bool inside)
{
    stylusInside_ = false;
    Button::engineTouchReleased(at, inside);
}

void TextureButton::acquireTexture()
{
    if (acquired_ || !texture_)
        return;
    DL_ASSERT(!texture_->isBackground(), "'%s': texture '%s' is %dx%d, larger than a sprite", name(),
              texture_->name(), texture_->width(), texture_->height());
    for (Screen screen : {Screen::Top, Screen::Bottom})
        if (includes(screens_, screen))
            texture_->acquire(screen);
    acquired_ = true;
}

void TextureButton::releaseTexture()
{
    if (!acquired_)
        return;
    for (Screen screen : {Screen::Top, Screen::Bottom})
        if (includes(screens_, screen))
            texture_->release(screen);
    acquired_ = false;
}
