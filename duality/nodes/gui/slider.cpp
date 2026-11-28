#include "duality/nodes/gui/slider.h"

#include "duality/audio/audio.h"
#include "duality/nodes/2d/node2d.h"

#include <cstdint>

DL_TYPE(Slider,
        DL_FIELD(editable),
        DL_FIELD(moveSound));

void Slider::engineValueShown()
{
    Node2D *grabber = getNode<Node2D>("Grabber");
    if (!grabber)
        return;
    // Along the box, in the slider's own space: from one end (minValue) to the other. In
    // raw integers, so a value on a whole pixel gives that pixel exactly.
    const int64_t span = int64_t(maxValue.raw()) - minValue.raw();
    const fx12 length = vertical() ? size.y : size.x;
    const fx12 along = span <= 0 ? fx12(0)
                                 : fx12::fromRaw(int32_t(int64_t(length.raw()) *
                                                         (int64_t(value().raw()) - minValue.raw()) / span));
    if (vertical())
        grabber->position.y = size.y / 2 - along;
    else
        grabber->position.x = along - size.x / 2;
}

void Slider::setFromPoint(Vector2 world)
{
    if (!editable)
        return;
    const Vector2 local = world - centre();
    const fx12 length = vertical() ? size.y : size.x;
    if (length <= 0)
        return;
    fx12 r = vertical() ? (size.y / 2 - local.y) / length : (local.x + size.x / 2) / length;
    r = r < 0 ? fx12(0) : (r > 1 ? fx12(1) : r);
    const int64_t span = int64_t(maxValue.raw()) - minValue.raw();
    moveByPlayer(fx12::fromRaw(int32_t(minValue.raw() + span * r.raw() / 4096)));
}

bool Slider::engineNavigate(Vector2 direction)
{
    const fx12 along = vertical() ? -direction.y : direction.x; // up is more on a VSlider
    if (along == 0)
        return false; // across the slider: the focus moves on
    if (editable)
        moveByPlayer(value() + (step > 0 ? step : (maxValue - minValue) / 16) * (along > 0 ? 1 : -1));
    return true;
}

void Slider::moveByPlayer(fx12 to)
{
    const fx12 before = value();
    setValue(to);
    if (value() != before && moveSound)
        audio::startEffect(*moveSound);
}
