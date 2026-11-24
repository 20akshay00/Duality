// The platform layer for the PC test build: just enough for the engine to
// link, plus counters that tests can inspect.
//
// core::panic throws test::Panic instead of halting, so CHECK_PANICS can
// observe it. Exceptions are disabled in the DS build, but this file is only
// ever compiled for the PC tests.

#include "tests/host_platform.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "tests/check.h"

#include <cstdarg>
#include <cstdio>

namespace core {

void panic(const char *file, int line, const char *fmt, ...)
{
    char message[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(message, sizeof message, fmt, args);
    va_end(args);
    throw test::Panic{std::string(message) + " (" + file + ":" + std::to_string(line) + ")"};
}

} // namespace core

namespace host_platform {

namespace {
Counters counters_;
int32_t nextTile_ = 0;
int nextImageTile_ = 1; // tile 0 stays blank
} // namespace

Counters &counters() { return counters_; }
void reset()
{
    counters_ = {};
    nextImageTile_ = 1;
}

} // namespace host_platform

namespace platform {

namespace {
const ScreenLayout LAYOUT{};
} // namespace

void init() {}
const ScreenLayout &screenLayout() { return LAYOUT; }
void pollInput(input::RawInput &raw) { raw = {}; }

TileHandle uploadTiles(Screen screen, const uint8_t *, int, int, SpriteFormat, int)
{
    auto &c = host_platform::counters();
    c.uploads[int(screen)]++;
    c.liveTiles[int(screen)]++;
    return TileHandle{host_platform::nextTile_++};
}

void freeTiles(Screen screen, TileHandle)
{
    auto &c = host_platform::counters();
    c.frees[int(screen)]++;
    c.liveTiles[int(screen)]--;
}

void setSpritePalette(Screen, int, const uint16_t *, int) {}
void setSpriteExtPalette(Screen, int, int, const uint16_t *, int) {}
void setBackdrop(Screen, uint16_t) {}
void uploadBgTiles(Screen, BgLayer, int, const uint8_t *, int) {}
void setBgPalette(Screen, int, int, const uint16_t *, int) {}

int uploadImageTiles(Screen screen, const uint8_t *, int count)
{
    auto &c = host_platform::counters();
    c.imageTiles[int(screen)] += count;
    const int first = host_platform::nextImageTile_; // one run after another (never reused)
    host_platform::nextImageTile_ += count;
    return first;
}

void freeImageTiles(Screen screen, int) { host_platform::counters().imageFrees[int(screen)]++; }
void setBgExtPalette(Screen, int, int, const uint16_t *, int) {}

void initAudio(const uint8_t *, uint32_t) { host_platform::counters().audio.push_back("init"); }
int playEffect(int id, int volume, int rate, bool interruptible)
{
    host_platform::counters().audio.push_back("effect " + std::to_string(id) + " " + std::to_string(volume) + " " +
                                              std::to_string(rate) + (interruptible ? "" : " kept"));
    return 100 + id; // a handle
}
void stopEffect(int handle) { host_platform::counters().audio.push_back("stop effect " + std::to_string(handle)); }
bool musicPlaying() { return host_platform::counters().musicPlaying; }
void startJingle(int id) { host_platform::counters().audio.push_back("jingle " + std::to_string(id)); }
void stopJingle() { host_platform::counters().audio.push_back("stop jingle"); }
bool jinglePlaying() { return host_platform::counters().jinglePlaying; }
void startMusic(int id, bool loop)
{
    host_platform::counters().audio.push_back("music " + std::to_string(id) + (loop ? " loop" : " once"));
}
void stopMusic() { host_platform::counters().audio.push_back("stop"); }
void setMusicVolume(int volume) { host_platform::counters().audio.push_back("volume " + std::to_string(volume)); }
int frameTimePercent() { return 0; }
uint32_t ticks() { return 0; }
uint32_t ticksToMicros(uint32_t t) { return t; }
void present(const DisplayState &) {}

} // namespace platform
