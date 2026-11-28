// Sound and music (docs/sound.html).
//
// A game's sounds are the files under its sounds/ folder, converted at build
// time; a sound's name is its path there without the extension:
//
//     sounds/fruit/catch.ogg   ->  "fruit/catch"   an effect
//     sounds/music/dark.xm     ->  "music/dark"    music (a tracker module)
//     sounds/music/title.mp3   ->  "music/title"   music (a recording, streamed)
//
// Effects and modules go into one soundbank (Maxmod's format) compiled into the
// program. A recording longer than 10 seconds (or one whose sounds/NAME.import.json
// says "stream": true) is music: it stays in the ROM's files and plays as a stream
// (audio/music_stream.h, docs/streaming.html). playMusic takes either kind of music.
//
//     audio::play("fruit/catch");                 // an effect: fire and forget
//     audio::play("fruit/catch", 0.5_fx, 1.5_fx); // half volume, 1.5x the pitch
//     audio::playMusic("music/dark");             // replaces the current song at once
//     audio::playMusic("music/boss", 30);         // fade out over 30 frames, the next one in over 30
//     audio::stopMusic(60);                       // fade to silence over a second
//     audio::playJingle("music/clear");           // a short module over the music, lowered meanwhile
//
// Effects overlap freely, each on a free hardware channel for its length (16
// channels, minus the music's); if none is free, Maxmod may cut an effect from
// audio::play short. One song plays at a time (Maxmod has one music player), so
// a change of music is a fade out, then in; asking for the song that is fading
// out turns the fade around. Jingles play on Maxmod's second player (modules of at
// most 4 channels); while one plays, the music is lowered to a quarter
// ("ducking"). Fades are counted in frames and advanced by update(), which the
// engine calls once per frame.
//
// The AudioStreamPlayer node (nodes/audio/audio_stream_player.h) uses the same
// functions for sounds a game controls.
//
// Unknown names, and a sound of the wrong kind (an effect given to playMusic, or
// the reverse), stop with a message.

#pragma once

#include "duality/core/math/fixed.h"

#include <cstdint>

enum class SoundKind : uint8_t
{
    Effect, // a recording (WAV, OGG, MP3), in RAM
    Music,  // a tracker module (XM, IT, S3M, MOD)
    Stream, // a recording played as music, streamed from the ROM's files (sounds/NAME.dls)
};

// One sound in the bank: its name, Maxmod's ID for it (a sample ID for an effect,
// a module ID for music; they differ between the DS and PC banks; 0 for a stream), and an
// effect's length in frames (60 per second, rounded up; 0 for music). The length
// is how the engine knows when an effect has ended: the DS's ARM9 can't ask.
struct SoundEntry
{
    const char *name;
    SoundKind kind;
    uint16_t id;
    uint16_t frames = 0;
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

const SoundBankData *bank();               // nullptr if the game has no sounds
const SoundEntry *find(const char *name);  // nullptr if there's no such sound
const SoundEntry *find(uint32_t id);       // by core::hashName(name), as scene files store it
inline bool isMusic(const SoundEntry &e) { return e.kind == SoundKind::Music || e.kind == SoundKind::Stream; }

// --- Effects ---
void play(const char *name, fx12 volume = 1, fx12 pitch = 1);
// An effect a caller keeps track of (not cut short for other sounds): a handle for
// stopEffect, 0 if it couldn't start. It lasts effectFrames(effect, pitch) frames.
int startEffect(const SoundEntry &effect, fx12 volume = 1, fx12 pitch = 1);
void stopEffect(int handle);
int effectFrames(const SoundEntry &effect, fx12 pitch = 1); // its length at that pitch (higher: shorter)
uint32_t frame(); // update() calls so far: a clock for effects' ends

// --- Music ---
void playMusic(const char *name, int fadeFrames = 0, bool loop = true, fx12 volume = 1);
void playMusic(const SoundEntry &song, int fadeFrames = 0, bool loop = true, fx12 volume = 1);
void stopMusic(int fadeFrames = 0);
const SoundEntry *music();      // the song playing or fading in (or next, during a fade out); nullptr if none
const SoundEntry *musicEnded(); // a song that played to its end (not looping) since the last call; else nullptr

// --- Jingles ---
void playJingle(const SoundEntry &jingle);
void stopJingle();
const SoundEntry *jingle();      // the jingle playing; nullptr if none
const SoundEntry *jingleEnded(); // one that played to its end since the last call; else nullptr

// Called by the engine: init() once after platform::init(), update() once per frame.
void init();
void update();

} // namespace audio
