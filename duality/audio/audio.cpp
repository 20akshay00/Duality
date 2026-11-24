#include "duality/audio/audio.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"

#include <algorithm>
#include <cstring>

namespace {

constexpr int FULL_VOLUME = 1024; // Maxmod's music volume

constinit const SoundBankData *bank_ = nullptr;
bool ready_ = false; // the platform has the bank

// Music: what plays, and the fade in progress.
//   Idle     nothing plays
//   FadeIn   `current` plays, its volume rising to full over `frames`
//   Full     `current` plays at full volume
//   FadeOut  `current` plays, its volume falling to 0 over `frames` from `from`;
//            then `next` starts (fading in over `nextFrames`), or nothing
enum class Phase : uint8_t
{
    Idle,
    FadeIn,
    Full,
    FadeOut,
};

struct Music
{
    Phase phase = Phase::Idle;
    const SoundEntry *current = nullptr;
    const SoundEntry *next = nullptr;
    bool nextLoop = true;
    int nextFrames = 0;
    int frames = 0, step = 0; // the fade's length and progress
    int from = FULL_VOLUME;   // the volume a fade out starts from
    int volume = 0;           // as last given to the platform
};
Music music_;

void setVolume(int volume)
{
    if (volume != music_.volume)
        platform::setMusicVolume(volume);
    music_.volume = volume;
}

const SoundEntry &lookup(const char *name, SoundKind kind)
{
    DL_ASSERT(bank_, "audio: there are no sounds (sound files go in the game's sounds/ folder): '%s'", name);
    const SoundEntry *e = audio::find(name);
    DL_ASSERT(e, "audio: no sound named '%s' (names are paths under sounds/ without the extension)", name);
    DL_ASSERT(e->kind == kind, "audio: '%s' is %s; use %s", name,
              e->kind == SoundKind::Music ? "music (a module)" : "an effect",
              e->kind == SoundKind::Music ? "audio::playMusic" : "audio::play");
    return *e;
}

void start(const SoundEntry &song, bool loop, int fadeFrames)
{
    music_.current = &song;
    music_.next = nullptr;
    music_.volume = -1; // force the first setVolume through
    setVolume(fadeFrames > 0 ? 0 : FULL_VOLUME);
    platform::startMusic(song.id, loop);
    music_.phase = fadeFrames > 0 ? Phase::FadeIn : Phase::Full;
    music_.frames = fadeFrames;
    music_.step = 0;
}

void stopNow()
{
    if (music_.current)
        platform::stopMusic();
    music_ = Music{};
}

} // namespace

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

void init()
{
    music_ = Music{};
    ready_ = bank_ && bank_->size > 0;
    if (ready_)
        platform::initAudio(bank_->bytes, bank_->size);
}

void play(const char *name, fx12 volume, fx12 pitch)
{
    const SoundEntry &e = lookup(name, SoundKind::Effect);
    if (!ready_)
        return;
    // volume: 1 -> 255; pitch: 1 -> 1024 (Maxmod's 6.10 fixed point).
    // (int(...): int32_t is `long` on the DS, and std::clamp wants one type.)
    const int v = std::clamp(int((volume.raw() * 255 + (1 << 11)) >> 12), 0, 255);
    const int rate = std::clamp(int(pitch.raw() >> 2), 1, 65535);
    platform::playEffect(e.id, v, rate);
}

void playMusic(const char *name, int fadeFrames, bool loop)
{
    const SoundEntry &song = lookup(name, SoundKind::Music);
    if (!ready_)
        return;
    fadeFrames = std::max(fadeFrames, 0);
    if (music_.current == &song && music_.phase != Phase::FadeOut)
        return; // already playing (or fading in)
    if (!music_.current || fadeFrames == 0)
    {
        stopNow();
        start(song, loop, fadeFrames);
        return;
    }
    // Fade the current song out (from where its volume is now), then start this one.
    if (music_.phase != Phase::FadeOut)
    {
        music_.phase = Phase::FadeOut;
        music_.frames = fadeFrames;
        music_.step = 0;
        music_.from = music_.volume;
    }
    music_.next = &song;
    music_.nextLoop = loop;
    music_.nextFrames = fadeFrames;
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
    if (music_.phase != Phase::FadeOut)
    {
        music_.phase = Phase::FadeOut;
        music_.frames = fadeFrames;
        music_.step = 0;
        music_.from = music_.volume;
    }
    music_.next = nullptr;
}

const char *music()
{
    if (music_.phase == Phase::FadeOut)
        return music_.next ? music_.next->name : "";
    return music_.current ? music_.current->name : "";
}

void update()
{
    switch (music_.phase)
    {
    case Phase::FadeIn:
        music_.step++;
        setVolume(FULL_VOLUME * music_.step / music_.frames);
        if (music_.step >= music_.frames)
            music_.phase = Phase::Full;
        break;
    case Phase::FadeOut:
        music_.step++;
        setVolume(music_.from * (music_.frames - music_.step) / music_.frames);
        if (music_.step >= music_.frames)
        {
            const SoundEntry *next = music_.next;
            const bool loop = music_.nextLoop;
            const int frames = music_.nextFrames;
            stopNow();
            if (next)
                start(*next, loop, frames);
        }
        break;
    case Phase::Idle:
    case Phase::Full:
        break;
    }
}

} // namespace audio
