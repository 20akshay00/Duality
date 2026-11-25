#include "duality/nodes/gui/button.h"

#include "duality/audio/audio.h"

DL_TYPE(Button,
        DL_FIELD(disabled),
        DL_FIELD(focusSound),
        DL_FIELD(pressSound),
        DL_SIGNAL(pressed));

void Button::press()
{
    if (disabled)
        return;
    if (pressSound)
        audio::startEffect(*pressSound);
    pressed.emit();
}

void Button::engineFocusChanged(bool focused, bool byNavigation)
{
    if (focused && byNavigation && focusSound)
        audio::startEffect(*focusSound);
}

void Button::engineTouchReleased(Vector2, bool inside)
{
    if (inside)
        press();
}
