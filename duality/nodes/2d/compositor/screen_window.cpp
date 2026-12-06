#include "duality/nodes/2d/compositor/screen_window.h"

DL_TYPE(ScreenWindow,
        DL_FIELD(shape),
        DL_FIELD(size),
        DL_FIELD(screens),
        DL_FIELD(insideLabels),
        DL_FIELD(insideFront),
        DL_FIELD(insideBack),
        DL_FIELD(insideSprites),
        DL_FIELD(insideEffects),
        DL_FIELD(outsideLabels),
        DL_FIELD(outsideFront),
        DL_FIELD(outsideBack),
        DL_FIELD(outsideSprites),
        DL_FIELD(outsideEffects));

namespace {

uint8_t rule(bool labels, bool front, bool back, bool sprites, bool effects)
{
    return uint8_t(window_rule::BG0 | (labels ? window_rule::BG1 : 0) | (front ? window_rule::BG2 : 0) |
                   (back ? window_rule::BG3 : 0) | (sprites ? window_rule::OBJ : 0) |
                   (effects ? window_rule::EFFECTS : 0));
}

} // namespace

uint8_t ScreenWindow::insideRule() const
{
    return rule(insideLabels, insideFront, insideBack, insideSprites, insideEffects);
}

uint8_t ScreenWindow::outsideRule() const
{
    return rule(outsideLabels, outsideFront, outsideBack, outsideSprites, outsideEffects);
}
