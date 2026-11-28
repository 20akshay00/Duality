#include "duality/render/screen_effects.h"

#include "duality/core/assert.h"

namespace screen {

namespace {

ScreenEffects effects_[SCREEN_COUNT];

void setEffect(Screen screen, ColorEffect effect, int level, uint8_t layers, const char *what)
{
    DL_ASSERT(level >= 0 && level <= MAX_EFFECT_LEVEL, "screen::%s: level %d is outside 0..%d", what, level,
              MAX_EFFECT_LEVEL);
    ScreenEffects &e = effects_[int(screen)];
    e.effect = level > 0 ? effect : ColorEffect::None;
    e.level = uint8_t(level);
    e.targets = level > 0 ? layers : 0;
}

} // namespace

void setBrightness(Screen screen, int level)
{
    DL_ASSERT(level >= -MAX_BRIGHTNESS && level <= MAX_BRIGHTNESS, "screen::setBrightness: %d is outside -%d..%d",
              level, MAX_BRIGHTNESS, MAX_BRIGHTNESS);
    effects_[int(screen)].brightness = int8_t(level);
}

void dim(Screen screen, int level, uint8_t layers) { setEffect(screen, ColorEffect::Darken, level, layers, "dim"); }

void brighten(Screen screen, int level, uint8_t layers)
{
    setEffect(screen, ColorEffect::Brighten, level, layers, "brighten");
}

void setMosaic(Screen screen, int size)
{
    DL_ASSERT(size >= 1 && size <= MAX_MOSAIC, "screen::setMosaic: size %d is outside 1..%d", size, MAX_MOSAIC);
    effects_[int(screen)].mosaic = uint8_t(size);
}

const ScreenEffects &effects(Screen screen) { return effects_[int(screen)]; }

void reset()
{
    for (ScreenEffects &e : effects_)
        e = ScreenEffects{};
}

void reset(Screen screen) { effects_[int(screen)] = ScreenEffects{}; }

} // namespace screen
