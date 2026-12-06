#include "duality/render/2d/screen_effects.h"

#include "duality/core/assert.h"

namespace screen {

namespace {

ScreenEffects effects_[ENGINE_COUNT];
Color tints_[ENGINE_COUNT] = {Color::white(), Color::white()};
Color backdrops_[ENGINE_COUNT] = {Color(0, 0), Color(0, 0)};

void setEffect(Engine screen, ColorEffect effect, int level, uint8_t layers, const char *what)
{
    DL_ASSERT(level >= 0 && level <= MAX_EFFECT_LEVEL, "screen::%s: level %d is outside 0..%d", what, level,
              MAX_EFFECT_LEVEL);
    ScreenEffects &e = effects_[int(screen)];
    e.effect = level > 0 ? effect : ColorEffect::None;
    e.level = uint8_t(level);
    e.targets = level > 0 ? layers : 0;
}

} // namespace

void setBrightness(Engine screen, int level)
{
    DL_ASSERT(level >= -MAX_BRIGHTNESS && level <= MAX_BRIGHTNESS, "screen::setBrightness: %d is outside -%d..%d",
              level, MAX_BRIGHTNESS, MAX_BRIGHTNESS);
    effects_[int(screen)].brightness = int8_t(level);
}

void dim(Engine screen, int level, uint8_t layers) { setEffect(screen, ColorEffect::Darken, level, layers, "dim"); }

void brighten(Engine screen, int level, uint8_t layers)
{
    setEffect(screen, ColorEffect::Brighten, level, layers, "brighten");
}

void setMosaic(Engine screen, int size)
{
    DL_ASSERT(size >= 1 && size <= MAX_MOSAIC, "screen::setMosaic: size %d is outside 1..%d", size, MAX_MOSAIC);
    effects_[int(screen)].mosaic = uint8_t(size);
}

void setEcho(Engine screen, int strength)
{
    DL_ASSERT(screen == Engine::Main || strength == 0,
              "screen::setEcho: only the main engine can capture its picture (swap the screens to echo the bottom)");
    DL_ASSERT(strength >= 0 && strength <= 15, "screen::setEcho: strength %d is outside 0..15", strength);
    effects_[int(screen)].echo = uint8_t(strength);
}

void setTint(Engine screen, Color tint) { tints_[int(screen)] = tint; }
Color tint(Engine screen) { return tints_[int(screen)]; }
void setBackdrop(Engine screen, Color color) { backdrops_[int(screen)] = color; }
Color backdrop(Engine screen) { return backdrops_[int(screen)]; }

const ScreenEffects &effects(Engine screen) { return effects_[int(screen)]; }

void reset()
{
    for (int s = 0; s < ENGINE_COUNT; s++)
        reset(Engine(s));
}

void reset(Engine screen)
{
    effects_[int(screen)] = ScreenEffects{};
    tints_[int(screen)] = Color::white();
    backdrops_[int(screen)] = Color(0, 0);
}

} // namespace screen
