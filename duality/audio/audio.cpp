#include "duality/audio/audio.h"

#include "duality/audio/chip_channels.h"
#include "duality/audio/music_stream.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/core/hash.h"
#include "duality/platform/platform.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

constexpr int FULL_VOLUME = 1024; // Maxmod's music volume
constexpr int DUCKED = 256;       // the music's level while a jingle plays (a quarter)
constexpr int DUCK_FRAMES = 8;    // how fast the music goes down and back up for a jingle
// On the DS the ARM7 reports what plays a little later than it's asked to start
// something: "has it ended?" answers "no" for this many frames after a start.
constexpr int GRACE_FRAMES = 4;

constinit const SoundBankData *bank_ = nullptr;
bool ready_ = false; // the platform has the bank
uint32_t frame_ = 0; // update() calls

// Music: what plays, and the fade in progress.
//   Idle     nothing plays
//   FadeIn   `current` plays, its level rising to full over `frames`
//   Full     `current` plays at full level
//   FadeOut  `current` plays, its level falling to 0 over `frames` from `from`;
//            then `next` starts (fading in over `nextFrames`), or nothing
enum class MusicFadePhase : uint8_t
{
    Idle,
    FadeIn,
    Full,
    FadeOut,
};

struct MusicState
{
    MusicFadePhase phase = MusicFadePhase::Idle;
    const SoundEntry *current = nullptr;
    bool loop = true;
    const SoundEntry *next = nullptr;
    bool nextLoop = true;
    int nextFrames = 0;
    fx12 nextVolume = 1;
    int frames = 0, step = 0; // the fade's length and progress
    int from = FULL_VOLUME;   // the level a fade out starts from
    int level = 0;            // the fade's level, 0-1024
    fx12 volume = 1;          // the caller's volume for this song
    uint32_t startedAt = 0;   // frame_ when it started
    const SoundEntry *ended = nullptr; // played to its end, not yet reported
};
MusicState music_;

struct JingleState
{
    const SoundEntry *current = nullptr;
    uint32_t startedAt = 0;
    const SoundEntry *ended = nullptr;
    int duck = FULL_VOLUME; // the music's ducking factor, 256-1024
    fx12 volume = 1;        // the caller's volume for this jingle
};
JingleState jingle_;

int sent_ = -1; // the music volume last given to the platform
int sentJingle_ = -1; // the jingle's
fx12 musicVolume_ = 1, effectsVolume_ = 1; // the game's (setMusicVolume, setEffectsVolume)
bool effectsVolumeChanged_ = false; // since the last update()
bool playersFollow_ = false;        // the next frame's players send their effects' new volume
ChipChannels chips_;
Recording *recording_ = nullptr; // being recorded into

// A volume of the platform's 0-1024 times a caller's.
int scaled(int volume, fx12 by) { return int(std::clamp<int64_t>((int64_t(volume) * by.raw()) >> 12, 0, FULL_VOLUME)); }

void applyJingleVolume()
{
    const int v = scaled(scaled(FULL_VOLUME, jingle_.volume), musicVolume_);
    if (v != sentJingle_)
        platform::setJingleVolume(v);
    sentJingle_ = v;
}

// What the platform's music volume should be: fade level x ducking x caller's volume x the game's.
void applyVolume()
{
    int v = music_.level * jingle_.duck / FULL_VOLUME;
    v = scaled(scaled(v, music_.volume), musicVolume_);
    if (v != sent_)
    {
        platform::setMusicVolume(v);
        music_stream::setVolume(v);
    }
    sent_ = v;
}

const SoundEntry &lookup(const char *name)
{
    DL_ASSERT(bank_, "audio: there are no sounds (sound files go in the game's sounds/ folder): '%s'", name);
    const SoundEntry *e = audio::find(name);
    DL_ASSERT(e, "audio: no sound named '%s' (names are paths under sounds/ without the extension)", name);
    return *e;
}

const char *kindText(const SoundEntry &e)
{
    switch (e.kind)
    {
    case SoundKind::Music: return "music (a module)";
    case SoundKind::Stream: return "music (a streamed recording)";
    case SoundKind::Chip: return "an effect (a chip sound)";
    default: return "an effect (a recording)";
    }
}

void requireKind(const SoundEntry &e, SoundKind kind, const char *use)
{
    DL_ASSERT(e.kind == kind, "audio: '%s' is %s; %s", e.name, kindText(e), use);
}

void requireEffect(const SoundEntry &e, const char *use)
{
    DL_ASSERT(audio::isEffect(e), "audio: '%s' is %s; %s", e.name, kindText(e), use);
}

const ChipSound &chipOf(const SoundEntry &e)
{
    DL_ASSERT(bank_ && e.id < bank_->chipCount, "audio: chip sound '%s' isn't in the bank", e.name);
    return bank_->chips[e.id];
}

void start(const SoundEntry &song, bool loop, int fadeFrames, fx12 volume)
{
    music_.current = &song;
    music_.loop = loop;
    music_.next = nullptr;
    music_.volume = volume;
    music_.level = fadeFrames > 0 ? 0 : FULL_VOLUME;
    sent_ = -1; // a new song: send its volume
    applyVolume();
    if (song.kind == SoundKind::Stream)
    {
        char path[160];
        std::snprintf(path, sizeof path, "sounds/%s.dls", song.name);
        if (!music_stream::start(path, loop))
            debug::log("audio: can't stream %s (not in the ROM's files?)", path);
    }
    else
        platform::startMusic(song.id, loop);
    music_.phase = fadeFrames > 0 ? MusicFadePhase::FadeIn : MusicFadePhase::Full;
    music_.frames = fadeFrames;
    music_.step = 0;
    music_.startedAt = frame_;
}

void stopNow()
{
    if (music_.current && music_.current->kind == SoundKind::Stream)
        music_stream::stop();
    else if (music_.current)
        platform::stopMusic();
    const SoundEntry *ended = music_.ended;
    music_ = MusicState{};
    music_.ended = ended;
}

void beginFadeOut(int frames)
{
    if (music_.phase == MusicFadePhase::FadeOut)
        return;
    music_.phase = MusicFadePhase::FadeOut;
    music_.frames = frames;
    music_.step = 0;
    music_.from = music_.level;
}

} // namespace

// Recording's length is audio's to set.
struct RecordingAccess
{
    static void setLength(Recording &r, int length) { r.length_ = length; }
    static int8_t *buffer(const Recording &r) { return r.buffer_; } // (playback writes the header before it)
};

namespace audio {

BankRegistration::BankRegistration(const SoundBankData &bank) { bank_ = &bank; }

const SoundBankData *bank() { return bank_; }

const SoundEntry *find(const char *name)
{
    if (!bank_)
        return nullptr;
    for (int i = 0; i < bank_->count; i++)
        if (std::strcmp(bank_->entries[i].name, name) == 0)
            return &bank_->entries[i];
    return nullptr;
}

const SoundEntry *find(uint32_t id)
{
    if (!bank_)
        return nullptr;
    for (int i = 0; i < bank_->count; i++)
        if (core::hashName(bank_->entries[i].name) == id)
            return &bank_->entries[i];
    return nullptr;
}

void init()
{
    music_ = MusicState{};
    jingle_ = JingleState{};
    sent_ = -1;
    sentJingle_ = -1;
    musicVolume_ = effectsVolume_ = 1;
    effectsVolumeChanged_ = playersFollow_ = false;
    frame_ = 0;
    chips_ = ChipChannels{}; // (no channel plays before init: nothing to stop)
    recording_ = nullptr;
    ready_ = bank_ && bank_->count > 0; // (a bank of streams or chip sounds only has no bytes: size 0)
    if (ready_)
        platform::initAudio(bank_->bytes, bank_->size);
    if (ready_ && bank_->chipCount > 0)
        platform::reserveChipChannels(ChipChannels::MASK);
}

// volume: 1 -> 255, times the game's effects volume; pan: -1..1 -> 0..255, 0 -> 128 (a chip channel's
// is half: 0..127, 64); pitch: 1 -> 1024 (Maxmod's 6.10 fixed point).
// (int(...): int32_t is `long` on the DS, and std::clamp wants one type.)
static int effectVolume(fx12 volume)
{
    return std::clamp(int(((volume * effectsVolume_).raw() * 255 + (1 << 11)) >> 12), 0, 255);
}
static int effectPan(fx12 pan) { return std::clamp(128 + int(pan.raw() >> 5), 0, 255); }
static int chipPan(fx12 pan) { return effectPan(pan) >> 1; }
static int effectRate(fx12 pitch) { return std::clamp(int(pitch.raw() >> 2), 1, 65535); }

void play(const char *name, fx12 volume, fx12 pitch, fx12 pan)
{
    const SoundEntry &e = lookup(name);
    requireEffect(e, "use audio::playMusic");
    if (!ready_)
        return;
    if (e.kind == SoundKind::Chip)
        chips_.play(chipOf(e), volume * effectsVolume_, pitch, chipPan(pan));
    else
        platform::playEffect(e.id, effectVolume(volume), effectPan(pan), effectRate(pitch), true);
}

int startEffect(const SoundEntry &e, fx12 volume, fx12 pitch, fx12 pan)
{
    requireEffect(e, "music plays with audio::playMusic");
    if (!ready_)
        return 0;
    if (e.kind == SoundKind::Chip)
        return chips_.play(chipOf(e), volume * effectsVolume_, pitch, chipPan(pan));
    return platform::playEffect(e.id, effectVolume(volume), effectPan(pan), effectRate(pitch), false);
}

void setEffectLevels(int handle, fx12 volume, fx12 pan)
{
    if (!handle || !ready_)
        return;
    if (handle & ChipChannels::HANDLE_BIT)
        chips_.setLevels(handle, volume * effectsVolume_, chipPan(pan));
    else
        platform::setEffectLevels(handle, effectVolume(volume), effectPan(pan));
}

void setMusicVolume(fx12 volume) { musicVolume_ = std::clamp(volume, fx12(0), fx12(1)); }
fx12 musicVolume() { return musicVolume_; }

void setEffectsVolume(fx12 volume)
{
    volume = std::clamp(volume, fx12(0), fx12(1));
    effectsVolumeChanged_ = effectsVolumeChanged_ || volume != effectsVolume_;
    effectsVolume_ = volume;
}
fx12 effectsVolume() { return effectsVolume_; }

int effectFrames(const SoundEntry &e, fx12 pitch)
{
    if (e.kind == SoundKind::Chip) // its envelope's length, at any pitch
        return e.frames;
    const int rate = effectRate(pitch); // 1024 = as recorded
    return int((int64_t(e.frames) * 1024 + rate - 1) / rate);
}

uint32_t frame() { return frame_; }

void stopEffect(int handle)
{
    if (!handle || !ready_)
        return;
    if (handle & ChipChannels::HANDLE_BIT)
        chips_.stop(handle);
    else
        platform::stopEffect(handle);
}

void startRecording(Recording &into)
{
    stopRecording();
    RecordingAccess::setLength(into, 0);
    recording_ = &into;
    platform::setMicActive(true); // (the app keeps it on while recording_ is set)
    platform::recordMic(RecordingAccess::buffer(into), into.capacity());
}

void stopRecording()
{
    if (!recording_)
        return;
    platform::recordMic(nullptr, 0);
    RecordingAccess::setLength(*recording_, platform::micRecorded());
    recording_ = nullptr;
}

const Recording *recording() { return recording_; }

int playRecording(const Recording &r, fx12 volume, fx12 pitch, fx12 pan)
{
    const int count = r.length() & ~3; // whole words
    if (count == 0)
        return 0;
    if (!ready_) // a game without sounds of its own: start Maxmod for this
    {
        platform::initAudio(nullptr, 0);
        ready_ = true;
    }
    return platform::playSamples(RecordingAccess::buffer(r), count, platform::MIC_RATE, effectVolume(volume), effectPan(pan),
                                 effectRate(pitch));
}

int recordingFrames(const Recording &r, fx12 pitch)
{
    return int((int64_t(r.frames()) * 1024 + effectRate(pitch) - 1) / effectRate(pitch));
}

void playMusic(const char *name, int fadeFrames, bool loop, fx12 volume)
{
    playMusic(lookup(name), fadeFrames, loop, volume);
}

void playMusic(const SoundEntry &song, int fadeFrames, bool loop, fx12 volume)
{
    DL_ASSERT(audio::isMusic(song), "audio: '%s' is an effect (a recording in RAM); use audio::play", song.name);
    if (!ready_)
        return;
    fadeFrames = std::max(fadeFrames, 0);
    if (music_.current == &song)
    {
        music_.volume = volume;
        if (music_.phase == MusicFadePhase::FadeOut) // asked for again while leaving: turn the fade around
        {
            const int frames = fadeFrames > 0 ? fadeFrames : 1;
            music_.phase = MusicFadePhase::FadeIn;
            music_.frames = frames;
            music_.step = music_.level * frames / FULL_VOLUME;
            music_.next = nullptr;
        }
        applyVolume();
        return;
    }
    if (!music_.current || fadeFrames == 0)
    {
        stopNow();
        start(song, loop, fadeFrames, volume);
        return;
    }
    // Fade the current song out (from where its level is now), then start this one.
    beginFadeOut(fadeFrames);
    music_.next = &song;
    music_.nextLoop = loop;
    music_.nextFrames = fadeFrames;
    music_.nextVolume = volume;
}

void stopMusic(int fadeFrames)
{
    if (!music_.current)
        return;
    if (fadeFrames <= 0)
    {
        stopNow();
        return;
    }
    beginFadeOut(fadeFrames);
    music_.next = nullptr;
}

const SoundEntry *music()
{
    if (music_.phase == MusicFadePhase::FadeOut)
        return music_.next;
    return music_.current;
}

const SoundEntry *musicEnded()
{
    const SoundEntry *e = music_.ended;
    music_.ended = nullptr;
    return e;
}

void playJingle(const SoundEntry &jingle, fx12 volume)
{
    requireKind(jingle, SoundKind::Music, "a jingle is a module (at most 4 channels)");
    if (!ready_)
        return;
    jingle_.volume = volume;
    applyJingleVolume();
    platform::startJingle(jingle.id);
    jingle_.current = &jingle;
    jingle_.startedAt = frame_;
}

void stopJingle()
{
    if (!jingle_.current)
        return;
    platform::stopJingle();
    jingle_.current = nullptr;
}

const SoundEntry *jingle() { return jingle_.current; }

const SoundEntry *jingleEnded()
{
    const SoundEntry *e = jingle_.ended;
    jingle_.ended = nullptr;
    return e;
}

bool needsFrame() { return music_.ended || jingle_.ended || playersFollow_; }

void update()
{
    frame_++;
    music_stream::update(); // the stream's next blocks from the ROM
    chips_.update();
    playersFollow_ = effectsVolumeChanged_;
    effectsVolumeChanged_ = false;
    if (recording_) // how far it has got; full: it stops by itself
    {
        RecordingAccess::setLength(*recording_, platform::micRecorded());
        if (recording_->length() >= recording_->capacity())
            stopRecording();
    }

    // A song that doesn't loop ends by itself.
    if (music_.current && !music_.loop && music_.phase != MusicFadePhase::FadeOut && frame_ - music_.startedAt >= GRACE_FRAMES &&
        !(music_.current->kind == SoundKind::Stream ? music_stream::active() : platform::musicPlaying()))
    {
        music_.ended = music_.current;
        stopNow();
    }

    switch (music_.phase)
    {
    case MusicFadePhase::FadeIn:
        music_.step++;
        music_.level = FULL_VOLUME * music_.step / music_.frames;
        if (music_.step >= music_.frames)
            music_.phase = MusicFadePhase::Full;
        break;
    case MusicFadePhase::FadeOut:
        music_.step++;
        music_.level = music_.from * (music_.frames - music_.step) / music_.frames;
        if (music_.step >= music_.frames)
        {
            const SoundEntry *next = music_.next;
            const bool loop = music_.nextLoop;
            const int frames = music_.nextFrames;
            const fx12 volume = music_.nextVolume;
            stopNow();
            if (next)
                start(*next, loop, frames, volume);
        }
        break;
    case MusicFadePhase::Idle:
    case MusicFadePhase::Full:
        break;
    }

    // A jingle: the music ducks while it plays and comes back after.
    if (jingle_.current && frame_ - jingle_.startedAt >= GRACE_FRAMES && !platform::jinglePlaying())
    {
        jingle_.ended = jingle_.current;
        jingle_.current = nullptr;
    }
    const int target = jingle_.current ? DUCKED : FULL_VOLUME;
    const int stepSize = (FULL_VOLUME - DUCKED) / DUCK_FRAMES;
    if (jingle_.duck > target)
        jingle_.duck = std::max(target, jingle_.duck - stepSize);
    else if (jingle_.duck < target)
        jingle_.duck = std::min(target, jingle_.duck + stepSize);

    if (jingle_.current)
        applyJingleVolume();
    if (music_.current)
        applyVolume();
}

} // namespace audio
