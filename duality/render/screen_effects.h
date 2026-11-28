// Engine effects a scene sets: brightness, dim, mosaic (docs/transitions.html,
// sections 2 and 6). Each screen has its own; they belong to the current scene
// and reset when it changes.
//
//     screen::dim(Engine::Main, 10);              // the playfield darker; Labels stay bright
//     screen::setBrightness(Engine::Sub, -8); // the whole screen halfway to black
//     screen::setMosaic(Engine::Main, 4);         // blocks of 4x4 pixels
//
// The renderer copies them into the frame's DisplayState (ScreenEffects); the
// platform writes them to the hardware. Costs nothing per frame on the DS.

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

namespace screen {

// Which layers a dim (or brighten) applies to; combine with |.
namespace Layers {
constexpr uint8_t Labels = fx_target::BG1;
constexpr uint8_t Images = fx_target::BG2 | fx_target::BG3; // Background2D
constexpr uint8_t Sprites = fx_target::OBJ;
constexpr uint8_t Backdrop = fx_target::BACKDROP;
constexpr uint8_t Game = Images | Sprites | Backdrop; // everything but text: the default
} // namespace Layers

// Master brightness: -16 black .. 0 normal .. 16 white. The whole screen, text too.
void setBrightness(Engine engine, int level);

// Darken (dim) or brighten `layers` by level 0..16 (16: black / white). One of the
// two per screen: setting one replaces the other. Level 0 turns it off.
void dim(Engine engine, int level, uint8_t layers = Layers::Game);
void brighten(Engine engine, int level, uint8_t layers = Layers::Game);

// Pixelate the screen into blocks of size x size pixels, 1..16 (1: off).
void setMosaic(Engine engine, int size);

// The echo (display capture, docs/compositor.html section 4): each frame shows the new
// picture blended with the last one, `strength` sixteenths of the old, 0..15 (0: off).
// Moving things leave fading trails. The main engine only (on whichever screen it drives);
// while it is on, that engine's sprites must fit in 64 KB of VRAM (half: the capture
// borrows the other half's bank), checked when it turns on.
void setEcho(Engine engine, int strength);

const ScreenEffects &effects(Engine engine);

// Engine: all effects off (on a scene change).
void reset();
// Engine: one screen's effects off (a Single scene replaced, scene_stage.h).
void reset(Engine engine);

} // namespace screen
