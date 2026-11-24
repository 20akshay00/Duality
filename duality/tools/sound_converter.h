// The sound converter: a game's sounds/ folder -> one soundbank compiled into the
// game. PC only. Design: docs/sound.html, section 5. Run by dlscene during the build.
//
// Sounds live under one folder (SOUNDDIR, default sounds/), searched recursively;
// a sound's name is its path there without the extension ("fruit/catch").
//
//   effects  .wav (any common encoding, read with dr_wav), .ogg (stb_vorbis):
//            decoded, averaged to mono, resampled down to at most MAX_RATE (never
//            up), written as 16-bit WAVs for mmutil;
//   music    .xm, .it, .s3m, .mod (tracker modules): given to mmutil as they are.
//
// Every file is given a generated name in the work folder (s0000.wav, m0000.xm), so
// that files with the same name in different folders don't clash in mmutil's IDs.
// mmutil (BlocksDS' Maxmod utility) packs them into soundbank.bin and a header of
// IDs, once per platform: `-d` for the DS; without it for the PC's headless Maxmod.
// The IDs are read back from that header (they differ between the two formats).

#pragma once

#include "duality/audio/audio.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

constexpr int MAX_SOUND_RATE = 22050;

struct SoundFile
{
    std::string path;  // as found
    std::string name;  // "fruit/catch"
    SoundKind kind;
};

// Mono samples, -1..1.
struct Pcm
{
    int rate = 0;
    std::vector<float> samples;
    double seconds() const { return rate ? double(samples.size()) / rate : 0; }
};

// Every sound file under `root`, recursively, sorted by path; empty if there's no such folder.
std::vector<SoundFile> findSoundFiles(const std::string &root);

// Decode an effect (.wav / .ogg) to mono. Problems go to `errors` as "path: error: ...".
bool readEffect(const std::string &path, Pcm &out, std::vector<std::string> &errors);

// Stereo (or more) interleaved samples -> their average.
std::vector<float> toMono(const float *interleaved, size_t frames, int channels);

// Down to `maxRate` if higher: each output sample is the average of the input
// samples it covers (a simple low-pass against aliasing). Unchanged otherwise.
Pcm resample(const Pcm &in, int maxRate);

bool writeWav16(const std::string &path, const Pcm &pcm);

// How long an effect plays, in frames at 60 per second (rounded up, at most 65535).
uint16_t effectLengthFrames(const Pcm &pcm);

// mmutil's header: "#define SFX_S0003 5" / "#define MOD_M0000 0" -> {"SFX_S0003": 5, ...}.
std::map<std::string, int> parseSoundHeader(const std::string &text);

// The generated sound.cpp: the bank's bytes and the name -> ID table. An empty
// list gives a file that registers no bank (the game has no sounds).
std::string soundToCpp(const std::vector<uint8_t> &bank, const std::vector<SoundEntry> &entries,
                       const std::vector<std::string> &names);
