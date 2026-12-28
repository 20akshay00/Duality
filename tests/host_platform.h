// Observations from the fake platform layer used by the PC tests.

#pragma once

#include "duality/platform/camera.h"
#include "duality/platform/os.h"
#include "duality/platform/platform.h"
#include "duality/platform/screen_plan.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace host_platform {

struct Counters
{
    int uploads[2] = {0, 0}; // per screen
    int frees[2] = {0, 0};
    int liveTiles[2] = {0, 0}; // uploads - frees
    int imageTiles[2] = {0, 0}; // image-layer tiles uploaded
    int imageFrees[2] = {0, 0}; // image-layer runs freed
    int imageWrites[2] = {0, 0}; // tiles written into reserved runs (writeImageTiles)
    std::map<size_t, uint8_t> imageTileBytes; // what writeImageTiles wrote: byte (tile * 64 + i)
    // Audio calls, in order: "init", "effect 5 255 1024", "music 1 loop", "stop", "volume 512".
    std::vector<std::string> audio;
    int spriteBlocksFree = -1;            // reserveSpriteBlocks fails past this many (-1: never)
    ScreenPlan plans[2] = {ScreenPlan::standard(), ScreenPlan::standard()}; // as set (setScreenPlan)
    int planChanges[2] = {0, 0};
    VramRecipe recipe = VramRecipe::twoD(); // as set (setVramRecipe)
    int recipeChanges = 0;
    std::map<int32_t, uint8_t> textureBytes;    // writeTextureMemory: byte offset -> value
    std::map<int32_t, uint16_t> texturePalette; // writeTexturePalette: byte offset -> colour
    int spriteWrites = 0;                 // writeSpriteBlocks calls
    std::vector<uint8_t> lastSpriteWrite; // what the last one wrote
    // Palette memory as written: [screen] normal sprite palette, extended sprite and
    // background palettes [screen][palette], and the normal background palette.
    uint16_t spritePalette[2][256] = {};
    uint16_t spriteExtPalette[2][16][256] = {};
    uint16_t bgExtPalette[2][16][256] = {};
    uint16_t bgPalette[2][256] = {};
    // What the fake reports as playing (tests set these).
    bool musicPlaying = true, jinglePlaying = true;
    // The PCM stream as started (startPcmStream; fill is null when stopped): tests pull
    // samples through it, as the DS's interrupt would.
    platform::PcmFill pcmFill = nullptr;
    int pcmRate = 0, pcmChannels = 0;
    // The ROM's files (openRomFile), by path; and how many are open.
    std::map<std::string, std::vector<uint8_t>> romFiles;
    int romFilesOpen = 0;
    uint32_t vblanks = 0; // vblankCount
    // platform::ticks() moves on by this much each time it is read (a tick is a microsecond here),
    // so code with a time budget can be made to run out of it. 0: time stands still.
    uint32_t ticksPerRead = 0;
    uint32_t tickClock = 0;
    bool micActive = false;    // setMicActive
    bool micStarting = false;  // micStarting's answer
    // The cameras (updateCamera): what was asked for, and what the tests make of it.
    bool hasCameras = true;
    platform::CameraSource cameraWanted = platform::CameraSource::Off;
    uint16_t *cameraBuffers[2] = {};
    const uint16_t *cameraPicture = nullptr;
    uint32_t cameraPictureNumber = 0;
    bool cameraStarting = false;
    int cameraStops = 0; // stopCamera
    int8_t *recordTo = nullptr; // recordMic
    int recordCapacity = 0, recorded = 0;
    int battery = 15;          // batteryLevel's answer
    int batteryReads = 0;
    int backlight = 5;
};

Counters &counters();
void reset();

// The fake save storage: files in memory, and a power switch. `opsLeft` counts the
// changes (write, rename, remove) still allowed; at 0 the power goes: that change
// fails (a write leaves half its bytes, as a cut mid-write would), and so does
// every later one until powerOn().
struct Storage
{
    bool available = true;
    std::map<std::string, std::vector<uint8_t>> files;
    int opsLeft = -1; // -1: no limit
    bool powerOff = false;
    void powerOn() { powerOff = false; opsLeft = -1; }
};
Storage &storage();

// The fake card (save/card.h): files by path from its root ("roms/a.nds"); a folder is any
// prefix of a path that ends before a '/'.
struct Card
{
    bool present = true;
    bool failWrites = false;           // writeCardFile fails (a full or locked card)
    std::map<std::string, std::vector<uint8_t>> files;
    std::string startedProgram;        // the last path given to startProgram
    std::vector<uint8_t> rebootBlock;  // the last block given to rebootWithAutoload / rebootWithLauncherParam
};
Card &card();

// The game's own files in the ROM (platform/rom.h), by path from files/.
std::map<std::string, std::vector<uint8_t>> &gameFiles();

// The fake console: the settings readSettings reports, the clock, and how often
// the engine asked to sleep.
struct Console
{
    os::Settings settings;
    os::DateTime time;
    int sleeps = 0;
    bool wirelessOn = true;
};
Console &console();

} // namespace host_platform
