// Sound and music (docs/sound.html).
//
// A game's sounds are the files under its sounds/ folder, converted at build
// time into one soundbank (Maxmod's format) compiled into the program; a
// sound's name is its path there without the extension:
//
//     sounds/fruit/catch.ogg   ->  "fruit/catch"   an effect
//     sounds/music/dark.xm     ->  "music/dark"    music (a tracker module)
//
//     audio::play("fruit/catch");                 // an effect: fire and forget
//     audio::play("fruit/catch", 0.5_fx, 1.5_fx); // half volume, 1.5x the pitch
//     audio::playMusic("music/dark");             // replaces the current song at once
//     audio::playMusic("music/boss", 30);         // fade out over 30 frames, the next one in over 30
//     audio::stopMusic(60);                       // fade to silence over a second
//
// Effects overlap freely, each on a free hardware channel for its length (16
// channels, minus the music's); if none is free, Maxmod may cut a playing
// effect short. One song plays at a time (Maxmod has one music player), so a
// change of music is a fade out, then in. Fades are counted in frames and
// advanced by update(), which the engine calls once per frame.
//
// Unknown names, and an effect's name given to playMusic (or the reverse), stop
// with a message.

#pragma once

#include "duality/core/math/fixed.h"

#include <cstdint>

enum class SoundKind : uint8_t
{
    Effect, // a recording (WAV, OGG)
    Music,  // a tracker module (XM, IT, S3M, MOD)
};

// One sound in the bank: its name and Maxmod's ID for it (a sample ID for an
// effect, a module ID for music; they differ between the DS and PC banks).
struct SoundEntry
{
    const char *name;
    SoundKind kind;
    uint16_t id;
};

// The soundbank, written by the build into a generated sound.cpp.
struct SoundBankData
{
    const uint8_t *bytes; // mmutil's output for this platform
    uint32_t size;
    const SoundEntry *entries;
    uint16_t count;
};

namespace audio {

// The generated sound.cpp registers its bank with one of these (a global).
struct BankRegistration
{
    explicit BankRegistration(const SoundBankData &bank);
};

const SoundBankData *bank();                // nullptr if the game has no sounds
const SoundEntry *find(const char *name);   // nullptr if there's no such sound

void play(const char *name, fx12 volume = 1, fx12 pitch = 1);
void playMusic(const char *name, int fadeFrames = 0, bool loop = true);
void stopMusic(int fadeFrames = 0);
const char *music(); // the song playing or fading in; "" if none

// Called by the engine: init() once after platform::init(), update() once per frame.
void init();
void update();

} // namespace audio
