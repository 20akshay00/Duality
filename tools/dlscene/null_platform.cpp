// The platform layer for dlscene: nothing to draw, no input. The converter
// links the engine's platform-neutral code (registry, textures, nodes), which
// refers to these functions, but never runs a frame. A panic (e.g. duplicate
// IDs found by registry::verify) prints the message and fails the build.

#include "duality/core/assert.h"
#include "duality/platform/platform.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace core {

void panic(const char *file, int line, const char *fmt, ...)
{
    std::fprintf(stderr, "dlscene: error: ");
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
    std::fprintf(stderr, " (%s:%d)\n", file, line);
    std::exit(1);
}

} // namespace core

namespace platform {

namespace {
const ScreenLayout LAYOUT{};
}

void init() {}
const ScreenLayout &screenLayout() { return LAYOUT; }
void pollInput(input::RawInput &raw) { raw = {}; }
TileHandle uploadTiles(Screen, const uint8_t *, int, int, SpriteFormat, int) { return TileHandle{0}; }
void freeTiles(Screen, TileHandle) {}
void setSpritePalette(Screen, int, const uint16_t *, int) {}
void setSpriteExtPalette(Screen, int, int, const uint16_t *, int) {}
void setBackdrop(Screen, uint16_t) {}
void uploadBgTiles(Screen, BgLayer, int, const uint8_t *, int) {}
void setBgPalette(Screen, int, int, const uint16_t *, int) {}
int uploadImageTiles(Screen, const uint8_t *, int) { return 1; }
void freeImageTiles(Screen, int) {}
void writeImageTiles(Screen, int, const uint8_t *, int) {}
void setBgExtPalette(Screen, int, int, const uint16_t *, int) {}
void initAudio(const uint8_t *, uint32_t) {}
int playEffect(int, int, int, bool) { return 0; }
void stopEffect(int) {}
bool musicPlaying() { return false; }
void startJingle(int) {}
void stopJingle() {}
bool jinglePlaying() { return false; }
void startMusic(int, bool) {}
void stopMusic() {}
void setMusicVolume(int) {}
int frameTimePercent() { return 0; }
uint32_t ticks() { return 0; }
uint32_t ticksToMicros(uint32_t t) { return t; }
void present(const DisplayState &) {}
void readSettings(os::Settings &) {}
os::DateTime localTime() { return {}; }
void sleepUntilLidOpens() {}
bool storageAvailable() { return false; }
int readFile(const char *, uint8_t *, int) { return -1; }
bool writeFile(const char *, const uint8_t *, int) { return false; }
bool renameFile(const char *, const char *) { return false; }
bool removeFile(const char *) { return true; }

} // namespace platform
