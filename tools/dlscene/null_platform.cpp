// The platform layer for dlscene: nothing to draw, no input. The converter
// links the engine's platform-neutral code (registry, textures, nodes), which
// refers to these functions, but never runs a frame. A panic (e.g. duplicate
// IDs found by registry::verify) prints the message and fails the build.

#include "duality/core/assert.h"
#include "duality/platform/camera.h"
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
bool replaying() { return false; }
const ScreenLayout &screenLayout() { return LAYOUT; }
void pollInput(input::RawInput &raw) { raw = {}; }
TileHandle uploadTiles(Engine, const uint8_t *, int, int, SpriteFormat, int) { return TileHandle{0}; }
void freeTiles(Engine, TileHandle) {}
void setScreenPlan(Engine, const ScreenPlan &) {}
void setVramRecipe(const VramRecipe &) {}
TileHandle reserveSpriteBlocks(Engine, int) { return TileHandle{}; }
void writeSpriteBlocks(Engine, TileHandle, const uint8_t *, int) {}
void setSpritePalette(Engine, int, const uint16_t *, int) {}
void setSpriteExtPalette(Engine, int, int, const uint16_t *, int) {}
void setBackdrop(Engine, uint16_t) {}
void uploadBgTiles(Engine, BgLayer, int, const uint8_t *, int) {}
void setBgPalette(Engine, int, int, const uint16_t *, int) {}
int uploadImageTiles(Engine, const uint8_t *, int) { return 1; }
void freeImageTiles(Engine, int) {}
void writeImageTiles(Engine, int, const uint8_t *, int) {}
void setBgExtPalette(Engine, int, int, const uint16_t *, int) {}
void writeTextureMemory(int32_t, const void *, int32_t) {}
void writeTexturePalette(int32_t, const uint16_t *, int) {}
void initAudio(const uint8_t *, uint32_t) {}
int playEffect(int, int, int, int, bool) { return 0; }
void setEffectLevels(int, int, int) {}
void stopEffect(int) {}
bool musicPlaying() { return false; }
void startJingle(int) {}
void stopJingle() {}
void setJingleVolume(int) {}
bool jinglePlaying() { return false; }
void startPcmStream(int, int, PcmFill) {}
void stopPcmStream() {}
int openRomFile(const char *) { return -1; }
int readRomFile(int, void *, int) { return 0; }
bool seekRomFile(int, uint32_t) { return false; }
void closeRomFile(int) {}
void startMusic(int, bool) {}
void stopMusic() {}
void setMusicVolume(int) {}
int frameTimePercent() { return 0; }
uint32_t vblankCount() { return 0; }
void reserveChipChannels(uint16_t) {}
void startChipChannel(int, bool, int, int, int, int) {}
void setChipChannel(int, int, int, int, int) {}
void stopChipChannel(int) {}
void setMicActive(bool) {}
bool micStarting() { return false; }
bool hasCameras() { return false; }
void updateCamera(CameraSource, uint16_t *const[2]) {}
const uint16_t *cameraPicture() { return nullptr; }
uint32_t cameraPictureNumber() { return 0; }
bool cameraStarting() { return false; }
void stopCamera() {}
void recordMic(int8_t *, int) {}
int micRecorded() { return 0; }
int playSamples(int8_t *, int, int, int, int, int) { return 0; }
int batteryLevel() { return 15; }
int setBacklight(int level) { return level; }
uint32_t ticks() { return 0; }
uint32_t ticksToMicros(uint32_t t) { return t; }
uint32_t geometrySendTicks() { return 0; }
void reportFrameSecond(int, int, uint32_t, uint32_t) {}
ThreeDLoad threeDLoad() { return {}; }
GxTestResults runGeometryTests(const uint32_t *, int) { return {}; }
void present(const DisplayState &) {}
void presentIdle() {}
bool needsEveryFrame() { return false; }
void readSettings(os::Settings &) {}
os::DateTime localTime() { return {}; }
void sleepUntilLidOpens() {}
void powerButtonHandled() {}
bool storageAvailable() { return false; }
int readFile(const char *, uint8_t *, int) { return -1; }
int readCardFile(const char *, uint32_t, uint8_t *, int) { return -1; }
int readGameFile(const char *, uint32_t, uint8_t *, int) { return -1; }
int gameFileSize(const char *) { return -1; }
bool listGameFolder(const char *, FolderEntryFunction, void *) { return false; }
bool listCardFolder(const char *, FolderEntryFunction, void *) { return false; }
bool writeCardFile(const char *, const uint8_t *, int) { return false; }
const char *cardRoot() { return ""; }
const char *startProgram(const char *) { return "no programs here"; }
const char *rebootWithAutoload(const uint8_t *) { return "no restarts here"; }
const char *rebootWithLauncherParam(const uint8_t *) { return "no restarts here"; }
const char *readWirelessOn(bool &) { return "no wireless here"; }
const char *setWirelessOn(bool) { return "no wireless here"; }
bool writeFile(const char *, const uint8_t *, int) { return false; }
bool renameFile(const char *, const char *) { return false; }
bool removeFile(const char *) { return true; }

} // namespace platform
