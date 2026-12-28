#include "editor/canvas/preview/preview_platform.h"

#include "duality/core/assert.h"
#include "duality/platform/pc/camera_test_card.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/camera.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/live_camera.h"
#include "duality/render/textures/texture.h"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

// The previews' bitmaps: any game's, so as much as a game can have (a game's own build has what its art needs).
alignas(4) uint8_t bitmapPixels[BitmapMemory::MOST_BYTES];
const BitmapMemory bitmapMemory(bitmapPixels, sizeof bitmapPixels);

} // namespace

namespace core {

void panic(const char *file, int line, const char *fmt, ...)
{
    char message[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(message, sizeof message, fmt, args);
    va_end(args);
    throw EnginePanic(std::string(message) + " (" + file + ":" + std::to_string(line) + ")");
}

} // namespace core

namespace preview_platform {

namespace {
uint16_t sharedPalette_[256] = {};

// The ROM's files the editor made (setRomFiles), and the ones open.
std::map<std::string, std::vector<uint8_t>> romFiles_;
struct OpenRomFile
{
    const std::vector<uint8_t> *bytes = nullptr; // nullptr: free
    uint32_t at = 0;
};
OpenRomFile open_[platform::ROM_FILES];
} // namespace

void setRomFiles(std::map<std::string, std::vector<uint8_t>> files)
{
    for (OpenRomFile &f : open_)
        f = {};
    romFiles_ = std::move(files);
}

DisplayEmulator &display()
{
    static DisplayEmulator emulator; // large (VRAM copies): made on first use, not at start-up
    return emulator;
}

const uint16_t *sharedPalette() { return sharedPalette_; }

} // namespace preview_platform

namespace platform {

namespace {
const ScreenLayout LAYOUT{};
DisplayEmulator &emu() { return preview_platform::display(); }
} // namespace

const char *const gameName = "duality-editor";

void init() {}
bool replaying() { return false; }
const ScreenLayout &screenLayout() { return LAYOUT; }
void pollInput(input::RawInput &raw) { raw = {}; }

TileHandle uploadTiles(Engine screen, const uint8_t *tiles, int width, int height, SpriteFormat format, int frames)
{
    return emu().upload(screen, tiles, width, height, format, frames);
}
void freeTiles(Engine screen, TileHandle tiles) { emu().free(screen, tiles); }
void setScreenPlan(Engine screen, const ScreenPlan &plan)
{
    emu().setPlan(screen, plan);
    // The canvas has no camera: a test card where the live picture will be.
    if (plan.layerWith(LayerRole::Camera) >= 0 && !camera::texture().directPixels())
    {
        static uint16_t card[CAMERA_PIXELS];
        drawCameraTestCard(card, true, CAMERA_WIDTH / 2 - 4);
        camera::texture().showDirect(card);
    }
}
void setVramRecipe(const VramRecipe &recipe) { emu().setRecipe(recipe); }
TileHandle reserveSpriteBlocks(Engine screen, int blocks) { return emu().reserve(screen, blocks); }
void writeSpriteBlocks(Engine screen, TileHandle tiles, const uint8_t *data, int bytes)
{
    emu().write(screen, tiles, data, bytes);
}
void setSpritePalette(Engine screen, int first, const uint16_t *colors, int count)
{
    if (screen == Engine::Main)
        for (int i = 0; i < count && first + i < 256; i++)
            preview_platform::sharedPalette_[first + i] = colors[i];
    emu().setPalette(screen, first, colors, count);
}
void setSpriteExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    emu().setExtPalette(screen, palette, first, colors, count);
}
void setBackdrop(Engine screen, uint16_t color) { emu().setBackdrop(screen, color); }
void uploadBgTiles(Engine screen, BgLayer layer, int first, const uint8_t *tiles, int count)
{
    emu().uploadBgTiles(screen, layer, first, tiles, count);
}
void setBgPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    emu().setBgPalette(screen, palette, first, colors, count);
}
int uploadImageTiles(Engine screen, const uint8_t *tiles, int count)
{
    return emu().uploadImageTiles(screen, tiles, count);
}
void freeImageTiles(Engine screen, int first) { emu().freeImageTiles(screen, first); }
void writeImageTiles(Engine screen, int at, const uint8_t *tiles, int count)
{
    emu().writeImageTiles(screen, at, tiles, count);
}
void setBgExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    emu().setBgExtPalette(screen, palette, first, colors, count);
}
void writeTextureMemory(int32_t offset, const void *data, int32_t bytes) { emu().writeTextureMemory(offset, data, bytes); }
void writeTexturePalette(int32_t offset, const uint16_t *colors, int count)
{
    emu().writeTexturePalette(offset, colors, count);
}

// No sound: the preview never plays any (SceneTree editor mode).
void initAudio(const uint8_t *, uint32_t) {}
int playEffect(int, int, int, int, bool) { return 0; }
void setEffectLevels(int, int, int) {}
void setJingleVolume(int) {}
void stopEffect(int) {}
void startMusic(int, bool) {}
void stopMusic() {}
void setMusicVolume(int) {}
bool musicPlaying() { return false; }
void startJingle(int) {}
void stopJingle() {}
bool jinglePlaying() { return false; }
void startPcmStream(int, int, PcmFill) {}
void stopPcmStream() {}
// Only the files the editor made (preview_platform::setRomFiles): the strings table, for the
// language picker.
int openRomFile(const char *path)
{
    const auto it = preview_platform::romFiles_.find(path);
    if (it == preview_platform::romFiles_.end())
        return -1;
    for (int i = 0; i < ROM_FILES; i++)
        if (!preview_platform::open_[i].bytes)
        {
            preview_platform::open_[i] = {&it->second, 0};
            return i;
        }
    return -1;
}
int readRomFile(int file, void *to, int bytes)
{
    preview_platform::OpenRomFile &f = preview_platform::open_[file];
    const int n = std::max(0, std::min(bytes, int(f.bytes->size()) - int(f.at)));
    std::memcpy(to, f.bytes->data() + f.at, size_t(n));
    f.at += uint32_t(n);
    return n;
}
bool seekRomFile(int file, uint32_t offset)
{
    preview_platform::OpenRomFile &f = preview_platform::open_[file];
    if (offset > f.bytes->size())
        return false;
    f.at = offset;
    return true;
}
void closeRomFile(int file) { preview_platform::open_[file] = {}; }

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
uint32_t ticks()
{
    using namespace std::chrono;
    return uint32_t(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}
uint32_t ticksToMicros(uint32_t t) { return t / 1000u; }
uint32_t geometrySendTicks() { return 0; }
void reportFrameSecond(int, int, uint32_t, uint32_t) {}
ThreeDLoad threeDLoad() { return {}; }

// Tests on a geometry engine of their own: the display's runs the frame's list at present, and the tests
// load the matrices they need (platform.h).
GxTestResults runGeometryTests(const uint32_t *words, int count)
{
    static GeometryEngine tester;
    return tester.runTests(words, count);
}

// The preview draws on demand (preview_scene.h), never through present().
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
