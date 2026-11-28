// WaveEffect: lines shifted sideways (or up and down) by a travelling sine wave
// (docs/compositor.html, section 3): water, heat haze, a dream, a wobbling title.
//
//     { "name": "Haze", "type": "WaveEffect", "parent": ".",
//       "props": { "amplitude": 3, "wavelength": 24, "speed": 6, "top": 120 } }
//
// Line y moves by amplitude * sin(phase + y / wavelength turns); the phase advances by
// `speed` 1/256 turns per frame. Only lines from `top` to `bottom` move.

#pragma once

#include "duality/nodes/2d/line_effect.h"

/// A travelling sine wave across the lines: each line of the chosen layers moves sideways (or up and
/// down) by a little more or less than the one above. Water, heat haze, dreams.
class WaveEffect : public LineEffect
{
    DL_NODE(WaveEffect, LineEffect)

public:
    /// The front image layer (BG2) waves.
    /// @group Layers
    bool front = true;
    /// The back image layer (BG3) waves.
    /// @group Layers
    bool back = true;
    /// The text (Labels) waves.
    /// @group Layers
    bool labels = false;
    /// How far a line moves, in pixels, at the wave's crest.
    /// @range 0 64
    int amplitude = 4;
    /// The wave's length, in lines.
    /// @range 2 512
    int wavelength = 32;
    /// How fast it travels: 1/256 of a wave per frame (negative: the other way).
    /// @range -128 128
    int speed = 4;
    /// Whether lines move up and down (stretching and squeezing, like a reflection) instead of
    /// sideways.
    bool vertical = false;
    /// The first line that moves (0..191).
    /// @range 0 192
    /// @group Lines
    int top = 0;
    /// The line after the last that moves (1..192).
    /// @range 0 192
    /// @group Lines
    int bottom = 192;

    void line(Engine engine, int y, LineState &state) const override;

protected:
    void engineProcess() override { phase_ = (phase_ + speed * 128) & 0x7FFF; } // 1/256 turn = 128 binary radians

private:
    int phase_ = 0; // binary radians (32768: a turn), wrapped by sinFx
};
