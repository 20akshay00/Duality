// The platform layer for the PC test build: just enough for the engine to
// link, plus counters that tests can inspect.
//
// core::panic throws test::Panic instead of halting, so CHECK_PANICS can
// observe it. Exceptions are disabled in the DS build, but this file is only
// ever compiled for the PC tests.

#include "tests/host_platform.h"

#include "duality/render/2d/map_chunk_cache.h"
#include "duality/render/textures/texture.h"
#include "duality/core/assert.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/platform.h"
#include "duality/platform/dsi_launcher_param.h"
#include "duality/platform/unlaunch_autoload.h"
#include "tests/check.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace {

// What a game's generated art.cpp and maps.cpp hand over.
alignas(4) uint8_t bitmapPixels[BitmapMemory::MOST_BYTES];
const BitmapMemory bitmapMemory(bitmapPixels, sizeof bitmapPixels);
uint16_t mapChunks[DL_MAP_CHUNKS][map_chunks::CELLS];
const MapChunkMemory mapChunkMemory(mapChunks);

} // namespace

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

Storage storage_;

Counters &counters() { return counters_; }
Storage &storage() { return storage_; }
std::map<std::string, std::vector<uint8_t>> &gameFiles()
{
    static std::map<std::string, std::vector<uint8_t>> files;
    return files;
}
Card &card()
{
    static Card c;
    return c;
}
Console &console()
{
    static Console c;
    return c;
}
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
bool replaying() { return false; }
const ScreenLayout &screenLayout() { return LAYOUT; }
void pollInput(input::RawInput &raw) { raw = {}; }

TileHandle uploadTiles(Engine screen, const uint8_t *, int, int, SpriteFormat, int)
{
    auto &c = host_platform::counters();
    c.uploads[int(screen)]++;
    c.liveTiles[int(screen)]++;
    return TileHandle{host_platform::nextTile_++};
}

void setScreenPlan(Engine screen, const ScreenPlan &plan)
{
    auto &c = host_platform::counters();
    const VramLayout layout = layoutVram(plan, assignVram(c.recipe).engines[int(screen)]);
    DL_ASSERT(layout.ok(), "screen plan: %s", layout.problem);
    c.plans[int(screen)] = plan;
    c.planChanges[int(screen)]++;
}

void setVramRecipe(const VramRecipe &recipe)
{
    auto &c = host_platform::counters();
    c.recipe = recipe;
    c.recipeChanges++;
    c.liveTiles[0] = c.liveTiles[1] = 0; // both engines' sprite memory emptied
}

TileHandle reserveSpriteBlocks(Engine screen, int blocks)
{
    auto &c = host_platform::counters();
    if (c.spriteBlocksFree >= 0 && blocks > c.spriteBlocksFree)
        return TileHandle{};
    c.uploads[int(screen)]++;
    c.liveTiles[int(screen)]++;
    return TileHandle{host_platform::nextTile_++};
}

void writeSpriteBlocks(Engine, TileHandle, const uint8_t *data, int bytes)
{
    auto &c = host_platform::counters();
    c.spriteWrites++;
    c.lastSpriteWrite.assign(data, data + bytes);
}

void freeTiles(Engine screen, TileHandle)
{
    auto &c = host_platform::counters();
    c.frees[int(screen)]++;
    c.liveTiles[int(screen)]--;
}

void setSpritePalette(Engine e, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        host_platform::counters().spritePalette[int(e)][first + i] = colors[i];
}
void setSpriteExtPalette(Engine e, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        host_platform::counters().spriteExtPalette[int(e)][palette][first + i] = colors[i];
}
void setBackdrop(Engine e, uint16_t color) { host_platform::counters().bgPalette[int(e)][0] = color; }
void uploadBgTiles(Engine, BgLayer, int, const uint8_t *, int) {}
void setBgPalette(Engine e, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 16; i++)
        host_platform::counters().bgPalette[int(e)][palette * 16 + first + i] = colors[i];
}

int uploadImageTiles(Engine screen, const uint8_t *, int count)
{
    auto &c = host_platform::counters();
    c.imageTiles[int(screen)] += count;
    const int first = host_platform::nextImageTile_; // one run after another (never reused)
    host_platform::nextImageTile_ += count;
    return first;
}

void freeImageTiles(Engine screen, int) { host_platform::counters().imageFrees[int(screen)]++; }
void writeImageTiles(Engine screen, int at, const uint8_t *tiles, int count)
{
    auto &c = host_platform::counters();
    c.imageWrites[int(screen)] += count;
    for (int i = 0; i < count * 64; i++) // kept for tests that look at the pixels
        c.imageTileBytes[size_t(at) * 64 + size_t(i)] = tiles[i];
}
void writeTextureMemory(int32_t offset, const void *data, int32_t bytes)
{
    for (int32_t i = 0; i < bytes; i++)
        host_platform::counters().textureBytes[offset + i] = static_cast<const uint8_t *>(data)[i];
}

void writeTexturePalette(int32_t offset, const uint16_t *colors, int count)
{
    for (int i = 0; i < count; i++)
        host_platform::counters().texturePalette[offset + 2 * i] = colors[i];
}

void setBgExtPalette(Engine e, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        host_platform::counters().bgExtPalette[int(e)][palette][first + i] = colors[i];
}

void initAudio(const uint8_t *, uint32_t) { host_platform::counters().audio.push_back("init"); }
// A pan in the log: only when it isn't the centre.
static std::string panText(int pan, int centre) { return pan == centre ? "" : " pan " + std::to_string(pan); }
int playEffect(int id, int volume, int pan, int rate, bool interruptible)
{
    host_platform::counters().audio.push_back("effect " + std::to_string(id) + " " + std::to_string(volume) + " " +
                                              std::to_string(rate) + (interruptible ? "" : " kept") + panText(pan, 128));
    return 100 + id; // a handle
}
void stopEffect(int handle) { host_platform::counters().audio.push_back("stop effect " + std::to_string(handle)); }
void setEffectLevels(int handle, int volume, int pan)
{
    host_platform::counters().audio.push_back("levels " + std::to_string(handle) + " " + std::to_string(volume) +
                                              panText(pan, 128));
}
void reserveChipChannels(uint16_t channels)
{
    host_platform::counters().audio.push_back("reserve chip channels " + std::to_string(channels));
}
void startChipChannel(int channel, bool noise, int rate, int volume, int pan, int duty)
{
    host_platform::counters().audio.push_back("chip " + std::to_string(channel) + (noise ? " noise " : " square ") +
                                              std::to_string(rate) + " " + std::to_string(volume) + " " +
                                              std::to_string(duty) + panText(pan, 64));
}
void setChipChannel(int channel, int rate, int volume, int pan, int duty)
{
    host_platform::counters().audio.push_back("chip set " + std::to_string(channel) + " " + std::to_string(rate) + " " +
                                              std::to_string(volume) + " " + std::to_string(duty) + panText(pan, 64));
}
void stopChipChannel(int channel) { host_platform::counters().audio.push_back("chip stop " + std::to_string(channel)); }
void setMicActive(bool on) { host_platform::counters().micActive = on; }
bool micStarting() { return host_platform::counters().micStarting; }
bool hasCameras() { return host_platform::counters().hasCameras; }
void updateCamera(CameraSource wanted, uint16_t *const pictures[2])
{
    host_platform::Counters &c = host_platform::counters();
    c.cameraWanted = wanted;
    c.cameraBuffers[0] = pictures[0];
    c.cameraBuffers[1] = pictures[1];
    if (wanted == CameraSource::Off)
        c.cameraPicture = nullptr;
}
const uint16_t *cameraPicture() { return host_platform::counters().cameraPicture; }
uint32_t cameraPictureNumber() { return host_platform::counters().cameraPictureNumber; }
bool cameraStarting() { return host_platform::counters().cameraStarting; }
void stopCamera()
{
    host_platform::counters().cameraStops++;
    host_platform::counters().cameraPicture = nullptr;
}
void recordMic(int8_t *to, int capacity)
{
    host_platform::Counters &c = host_platform::counters();
    c.recordTo = to;
    if (to)
    {
        c.recordCapacity = capacity;
        c.recorded = 0;
    }
}
int micRecorded() { return host_platform::counters().recorded; }
int playSamples(int8_t *, int count, int sampleRate, int volume, int pan, int rate)
{
    host_platform::counters().audio.push_back("samples " + std::to_string(count) + " " + std::to_string(sampleRate) + " " +
                                              std::to_string(volume) + " " + std::to_string(rate) + panText(pan, 128));
    return 200;
}
int batteryLevel()
{
    host_platform::counters().batteryReads++;
    return host_platform::counters().battery;
}
int setBacklight(int level) { return host_platform::counters().backlight = level; }
bool musicPlaying() { return host_platform::counters().musicPlaying; }
void startJingle(int id) { host_platform::counters().audio.push_back("jingle " + std::to_string(id)); }
void setJingleVolume(int volume) { host_platform::counters().audio.push_back("jingle volume " + std::to_string(volume)); }
void stopJingle() { host_platform::counters().audio.push_back("stop jingle"); }
bool jinglePlaying() { return host_platform::counters().jinglePlaying; }
void startMusic(int id, bool loop)
{
    host_platform::counters().audio.push_back("music " + std::to_string(id) + (loop ? " loop" : " once"));
}
void stopMusic() { host_platform::counters().audio.push_back("stop"); }
void setMusicVolume(int volume) { host_platform::counters().audio.push_back("volume " + std::to_string(volume)); }
void startPcmStream(int rate, int channels, PcmFill fill)
{
    host_platform::Counters &c = host_platform::counters();
    c.pcmFill = fill;
    c.pcmRate = rate;
    c.pcmChannels = channels;
    c.audio.push_back("stream " + std::to_string(rate) + " " + std::to_string(channels));
}
void stopPcmStream()
{
    host_platform::counters().pcmFill = nullptr;
    host_platform::counters().audio.push_back("stop stream");
}

// The ROM's files: host_platform::counters().romFiles, read in place.
namespace {
struct OpenRomFile
{
    const std::vector<uint8_t> *bytes = nullptr;
    size_t at = 0;
};
OpenRomFile romFiles[ROM_FILES];
OpenRomFile *romFile(int f) { return f >= 0 && f < ROM_FILES && romFiles[f].bytes ? &romFiles[f] : nullptr; }
} // namespace
int openRomFile(const char *path)
{
    host_platform::Counters &c = host_platform::counters();
    auto it = c.romFiles.find(path);
    if (it == c.romFiles.end())
        return -1;
    for (int i = 0; i < ROM_FILES; i++)
        if (!romFiles[i].bytes)
        {
            romFiles[i] = {&it->second, 0};
            c.romFilesOpen++;
            return i;
        }
    return -1;
}
int readRomFile(int file, void *to, int bytes)
{
    OpenRomFile *f = romFile(file);
    if (!f || bytes <= 0)
        return 0;
    const size_t n = std::min(size_t(bytes), f->bytes->size() - std::min(f->at, f->bytes->size()));
    if (n)
        std::memcpy(to, f->bytes->data() + f->at, n);
    f->at += n;
    return int(n);
}
bool seekRomFile(int file, uint32_t offset)
{
    OpenRomFile *f = romFile(file);
    if (!f || offset > f->bytes->size())
        return false;
    f->at = offset;
    return true;
}
void closeRomFile(int file)
{
    if (OpenRomFile *f = romFile(file))
    {
        *f = {};
        host_platform::counters().romFilesOpen--;
    }
}
int frameTimePercent() { return 0; }
uint32_t vblankCount() { return host_platform::counters().vblanks; }
uint32_t ticks() { return host_platform::counters().tickClock += host_platform::counters().ticksPerRead; }
uint32_t ticksToMicros(uint32_t t) { return t; }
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
void present(const DisplayState &) {}
void presentIdle() {}
bool needsEveryFrame() { return false; }

void readSettings(os::Settings &out) { out = host_platform::console().settings; }
os::DateTime localTime() { return host_platform::console().time; }
void sleepUntilLidOpens() { host_platform::console().sleeps++; }
void powerButtonHandled() {}

// Save storage: host_platform::storage().
namespace {
// May a change go ahead? False once the power is off; the change that finds the
// count at 0 turns it off.
bool change()
{
    host_platform::Storage &s = host_platform::storage();
    if (s.powerOff || !s.available)
        return false;
    if (s.opsLeft == 0)
    {
        s.powerOff = true;
        return false;
    }
    if (s.opsLeft > 0)
        s.opsLeft--;
    return true;
}
} // namespace

bool storageAvailable() { return host_platform::storage().available; }

int readFile(const char *name, uint8_t *out, int capacity)
{
    host_platform::Storage &s = host_platform::storage();
    auto it = s.files.find(name);
    if (!s.available || it == s.files.end())
        return -1;
    int n = int(it->second.size()) < capacity ? int(it->second.size()) : capacity;
    for (int i = 0; i < n; i++)
        out[i] = it->second[size_t(i)];
    return n;
}

bool writeFile(const char *name, const uint8_t *data, int size)
{
    host_platform::Storage &s = host_platform::storage();
    const bool wasOn = !s.powerOff && s.available;
    if (!change())
    {
        if (wasOn && s.powerOff) // cut in the middle of this write
            s.files[name] = std::vector<uint8_t>(data, data + size / 2);
        return false;
    }
    s.files[name] = std::vector<uint8_t>(data, data + size);
    return true;
}

bool renameFile(const char *from, const char *to)
{
    host_platform::Storage &s = host_platform::storage();
    if (!s.files.count(from) || s.files.count(to) || !change())
        return false;
    s.files[to] = std::move(s.files[from]);
    s.files.erase(from);
    return true;
}

namespace {
using FilesByPath = std::map<std::string, std::vector<uint8_t>>;

int readPart(const FilesByPath &files, const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    auto it = files.find(path);
    if (it == files.end())
        return -1;
    const size_t size = it->second.size();
    int n = 0;
    for (size_t i = offset; i < size && n < capacity; i++)
        out[n++] = it->second[i];
    return n;
}

bool listFolder(const FilesByPath &files, const char *path, FolderEntryFunction each, void *context)
{
    const std::string prefix = path[0] ? std::string(path) + "/" : std::string();
    std::string last; // a folder is listed once, however many files are in it
    bool found = prefix.empty();
    for (const auto &[name, bytes] : files)
    {
        if (name.compare(0, prefix.size(), prefix) != 0)
            continue;
        found = true;
        const std::string rest = name.substr(prefix.size());
        const size_t slash = rest.find('/');
        const std::string entry = rest.substr(0, slash);
        if (entry == last)
            continue;
        last = entry;
        each(entry.c_str(), slash != std::string::npos, context);
    }
    return found;
}
} // namespace

int readCardFile(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    const host_platform::Card &c = host_platform::card();
    return c.present ? readPart(c.files, path, offset, out, capacity) : -1;
}

int readGameFile(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    return readPart(host_platform::gameFiles(), path, offset, out, capacity);
}
int gameFileSize(const char *path)
{
    const auto it = host_platform::gameFiles().find(path);
    return it == host_platform::gameFiles().end() ? -1 : int(it->second.size());
}
bool listGameFolder(const char *path, FolderEntryFunction each, void *context)
{
    return listFolder(host_platform::gameFiles(), path, each, context);
}

bool writeCardFile(const char *path, const uint8_t *data, int size)
{
    host_platform::Card &c = host_platform::card();
    if (!c.present || c.failWrites)
        return false;
    c.files[path] = std::vector<uint8_t>(data, data + size);
    return true;
}

const char *cardRoot() { return host_platform::card().present ? "sd:/" : ""; }

const char *startProgram(const char *path)
{
    host_platform::card().startedProgram = path;
    return "the test platform starts nothing";
}

const char *rebootWithAutoload(const uint8_t *block)
{
    host_platform::card().rebootBlock.assign(block, block + UNLAUNCH_AUTOLOAD_SIZE);
    return "the test platform restarts nothing";
}

const char *rebootWithLauncherParam(const uint8_t *block)
{
    host_platform::card().rebootBlock.assign(block, block + DSI_LAUNCHER_PARAM_SIZE);
    return "the test platform restarts nothing";
}

const char *readWirelessOn(bool &on)
{
    on = host_platform::console().wirelessOn;
    return nullptr;
}

const char *setWirelessOn(bool on)
{
    host_platform::console().wirelessOn = on;
    return nullptr;
}

bool listCardFolder(const char *path, FolderEntryFunction each, void *context)
{
    const host_platform::Card &c = host_platform::card();
    return c.present && listFolder(c.files, path, each, context);
}

bool removeFile(const char *name)
{
    host_platform::Storage &s = host_platform::storage();
    if (!s.available)
        return false;
    if (!s.files.count(name))
        return true;
    if (!change())
        return false;
    s.files.erase(name);
    return true;
}

} // namespace platform
