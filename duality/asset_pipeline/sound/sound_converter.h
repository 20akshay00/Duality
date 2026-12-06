// The sound converter: a game's sounds/ folder -> one soundbank compiled into the
// game. PC only. Design: docs/learning/sound.html, section 5. Run by dlscene during the build.
//
// Sounds live under one folder (SOUNDDIR, default sounds/), searched recursively;
// a sound's name is its path there without the extension ("fruit/catch").
//
//   effects  .wav (any common encoding, read with dr_wav), .ogg (stb_vorbis), .mp3
//            (dr_mp3): decoded, averaged to mono, resampled down to at most MAX_RATE
//            (never up), written as 16-bit WAVs for mmutil;
//   music    .xm, .it, .s3m, .mod (tracker modules): given to mmutil as they are;
//   chip     .sfx.json (duality/asset_pipeline/sound/chip_sound_file.h): compiled into the generated file
//            as ChipSound data (audio/chip_sound.h), no samples, nothing for mmutil;
//   streams  recordings longer than 10 seconds, or with "stream": true in their import
//            settings (duality/asset_pipeline/sound/sound_import_settings.h): music played from the ROM's
//            files, not RAM. Decoded (stereo kept), resampled to at most MAX_STREAM_RATE,
//            encoded as IMA-ADPCM (duality/asset_pipeline/sound/stream_encoder.h) into
//            build/nitrofs/sounds/NAME.dls, which ndstool packs into the ROM.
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
constexpr int MAX_STREAM_RATE = 32768; // the DS's output rate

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

// Samples of one or two channels, interleaved, -1..1.
struct MultiPcm
{
    int rate = 0;
    int channels = 1;
    std::vector<float> samples;
    size_t frames() const { return channels ? samples.size() / size_t(channels) : 0; }
    double seconds() const { return rate ? double(frames()) / rate : 0; }
};

// Decode a recording (.wav / .ogg / .mp3), keeping stereo (more channels are averaged to
// mono). Problems go to `errors` as "path: error: ...".
bool readRecording(const std::string &path, MultiPcm &out, std::vector<std::string> &errors);
// The same, averaged to mono: an effect.
bool readEffect(const std::string &path, Pcm &out, std::vector<std::string> &errors);
// resample() for each channel.
MultiPcm resample(const MultiPcm &in, int maxRate);
MultiPcm toMono(const MultiPcm &in);
bool isRecordingFile(const std::string &path); // .wav, .ogg, .mp3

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

// The generated sound.cpp: the bank's bytes, the name -> ID table and the chip sounds (a chip
// sound's entry has its place in `chips` as its ID). An empty list gives a file that registers
// no bank (the game has no sounds).
std::string soundToCpp(const std::vector<uint8_t> &bank, const std::vector<SoundEntry> &entries,
                       const std::vector<std::string> &names, const std::vector<ChipSound> &chips = {});
