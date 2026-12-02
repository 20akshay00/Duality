#include "duality/nodes/gui/texture_button.h"

#include "duality/core/input/input.h"

DL_TYPE(TextureButton,
        DL_ACCESSOR(texture, texture, setTexture),
        DL_ACCESSOR(screens, screens, setScreens),
        DL_FIELD(drawAs),
        DL_FIELD(frameNormal),
        DL_FIELD(framePressed),
        DL_FIELD(frameFocused),
        DL_FIELD(frameDisabled));

int TextureButton::shownFrame() const
{
    int f = frameNormal;
    if (disabled)
        f = frameDisabled;
    else if (stylusInside_ || (hasFocus() && input::held("ui_accept")))
        f = framePressed;
    else if (hasFocus())
        f = frameFocused;
    return texture() && f >= 0 && f < texture()->frameCount() ? f : 0;
}

void TextureButton::setTexture(Texture *texture)
{
    image_.setTexture(texture, isInsideTree(), name());
    if (texture && size == Vector2{0, 0})
        size = {texture->width(), texture->height()}; // the box: the image
}

void TextureButton::engineEnterTree()
{
    Button::engineEnterTree();
    image_.acquire(name());
}

void TextureButton::engineExitTree()
{
    image_.release();
    stylusInside_ = false;
    Button::engineExitTree();
}

void TextureButton::engineTouchReleased(Vector2 at, bool inside)
{
    stylusInside_ = false;
    Button::engineTouchReleased(at, inside);
}

