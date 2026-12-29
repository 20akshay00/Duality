// The platform interface: everything the engine needs from the hardware.
//
// Declared once here, implemented per platform (platform/nds/*.cpp for the
// DS; tests/host_platform.cpp for the PC tests; later a PC host). The build
// compiles exactly one implementation, so these are plain function calls with
// no virtual dispatch.

#pragma once

#include "duality/core/input/input.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/os.h"
#include "duality/platform/screen_plan.h"

#include <cstdint>

namespace platform {

// Set up both screens for 2D sprites and the background layers of
// display_state.h. Called once by app::run before the scene enters the tree.
void init();

// True while the PC host plays an input script (--input, --frames, --capture). The DS's replays
// (`build REPLAY=`) are app::playReplay's, so the DS answers false.
bool replaying();

const ScreenLayout &screenLayout();

void pollInput(input::RawInput &raw);

// Video memory the shown frame uses is never reused or rewritten before the next present() (G11,
// platform/frame_safe_allocator.h): a freed run stays taken until then; a write into a run allocated
// since the last present() is copied at once, any other waits for VBlank (its source must stay
// unchanged until then). An allocation that finds room only in runs freed this frame blanks that
// screen for the rest of the frame (logged) instead of panicking.
//
// Sprite graphics: `frames` images of width x height (a legal sprite size), one
// after another, each in the hardware's tiled order (8x8 tiles, row-major, one
// tile after another) and in `format` (display_state.h). Copied into one run of
// sprite VRAM blocks, each frame starting on a block of its own (TileHandle).
// Panics if VRAM is full.
TileHandle uploadTiles(Engine engine, const uint8_t *tiles, int width, int height, SpriteFormat format,
                       int frames);
void freeTiles(Engine engine, TileHandle tiles);
// A run of `blocks` sprite VRAM blocks for pixels written later (bitmap sprites), or an
// invalid handle if there's no such run (no panic: the caller manages without). Freed
// with freeTiles.
TileHandle reserveSpriteBlocks(Engine engine, int blocks);
// `bytes` bytes into a run, from its start (at once into a new run, else in VBlank: above).
void writeSpriteBlocks(Engine engine, TileHandle tiles, const uint8_t *data, int bytes);

// The normal sprite palette memory: 256 entries, used by 4bpp sprites as 16
// palettes of 16 (palette p, colour i is entry p * 16 + i; i = 0 is transparent).
void setSpritePalette(Engine engine, int first, const uint16_t *colors, int count);
// Extended palette `palette` (0-15) of a screen: 256 entries, used by 8bpp sprites.
// Takes effect at the next present() (the DS copies them during VBlank).
void setSpriteExtPalette(Engine engine, int palette, int first, const uint16_t *colors, int count);
// The colour shown where nothing is drawn (entry 0 of background palette 0).
void setBackdrop(Engine engine, uint16_t color);

// Background tiles: `count` tiles of 32 bytes (8x8, 4 bits per pixel, two
// pixels per byte, the left one in the low nibble), written to tile numbers
// first.. of a layer. Copied at once, so call it outside of drawing (init, or
// later from present()).
void uploadBgTiles(Engine engine, BgLayer layer, int first, const uint8_t *tiles, int count);
// Background palette entries: palette 0-15, entries first.. (entry 0 is
// transparent in tiles; entry 0 of palette 0 is the backdrop).
void setBgPalette(Engine engine, int palette, int first, const uint16_t *colors, int count);

// The screen plan (platform/screen_plan.h): lay a screen's background VRAM out again for
// `plan`, at once. Everything on it in VRAM is gone (the layers' maps, the tile pool, the
// labels' and debug text's tiles): their owners upload again (render/textures/screen_plan_change.h).
// Panics if the plan doesn't fit what the VRAM recipe gives the engine.
void setScreenPlan(Engine engine, const ScreenPlan &plan);
// The VRAM recipe (platform/vram_recipe.h): map the nine banks anew, at once. Both engines'
// sprite memory is emptied and sized as the recipe gives it; the extended palettes are copied
// into their new banks at the next present(). The caller lays both screens out again after
// (setScreenPlan) and the sprites' owners upload again (render/textures/screen_plan_change.h).
void setVramRecipe(const VramRecipe &recipe);

// Image layers (display_state.h): `count` 8bpp tiles (64 bytes each, row by row)
// into one run of the screen's tile pool, copied at once. Returns the first tile
// number (>= 1: tile 0 stays blank). Panics if the pool has no such run.
// tiles == nullptr only reserves the run, for writeImageTiles to fill.
int uploadImageTiles(Engine engine, const uint8_t *tiles, int count);
// `count` tiles into a reserved run, from tile number `at` on (tiles made at run
// time, a few at a time: the Keyboard's). At once into a new run, else in VBlank (above).
void writeImageTiles(Engine engine, int at, const uint8_t *tiles, int count);
void freeImageTiles(Engine engine, int first);
// Extended background palette `palette` (0-15) of a screen: 256 entries, used by
// both image layers. Takes effect at the next present() (copied during VBlank).
void setBgExtPalette(Engine engine, int palette, int first, const uint16_t *colors, int count);

// 3D texture memory (docs/learning/3d.html, section 5b; render/textures/textures_3d.h hands out the offsets):
// `bytes` bytes (even) at byte `offset` of texture memory (the four slots' 512 KB address
// space), or `count` colours at byte `offset` of texture palette memory. Copied at once, the
// banks lent to the CPU for the copy, so the 3D picture may glitch for a frame: call while
// loading. Panics where the VRAM recipe maps no bank.
void writeTextureMemory(int32_t offset, const void *data, int32_t bytes);
void writeTexturePalette(int32_t offset, const uint16_t *colors, int count);

// Sound (Maxmod; docs/learning/sound.html). `bank` is mmutil's soundbank for this platform
// and must stay valid. IDs are the bank's: effects are sample IDs, music module IDs.
void initAudio(const uint8_t *bank, uint32_t size);
// An effect: volume 0-255 (255 = as recorded), pan 0 (left) to 255 (right), 128 the centre, rate in
// 1/1024 (1024 = as recorded). `interruptible`: when all channels are busy, Maxmod may cut it short
// for a newer sound. Returns a handle (0 if it couldn't start). (Whether it still
// plays can't be asked on the DS; the engine counts its length instead.)
int playEffect(int id, int volume, int pan, int rate, bool interruptible);
void stopEffect(int handle);
// A playing effect's volume and pan (nothing once it has ended, or for an interruptible one: its handle
// is no longer valid).
void setEffectLevels(int handle, int volume, int pan);
void startMusic(int id, bool loop); // replaces the song playing
void stopMusic();
void setMusicVolume(int volume); // 0-1024
bool musicPlaying();
// Jingles: Maxmod's second module player (modules of at most 4 channels).
void startJingle(int id);
void stopJingle();
void setJingleVolume(int volume); // 0-1024
bool jinglePlaying();
// A stream of 16-bit samples (recorded music; audio/music_stream.h), beside Maxmod's
// music and effects: `fill` writes `frames` frames (interleaved if stereo) and returns
// how many it wrote (the rest is silence). It's called while the stream plays, on the DS
// from an interrupt (Maxmod's stream timer, timer 0), on the PC from the audio thread: it
// must not read files or wait. One stream at a time; a second start replaces the first.
using PcmFill = int (*)(int16_t *out, int frames);
void startPcmStream(int rate, int channels, PcmFill fill);
void stopPcmStream();

// Chip sounds (audio/chip_sound.h): the DS's tone channels (8-13) and noise channels (14-15),
// driven by the engine once a frame. reserveChipChannels (a bit per channel) is called once,
// after initAudio: Maxmod stops using those channels (taken at start-up, never mid-game:
// taking a channel cuts the note Maxmod plays on it). rate: steps a second (CHIP_MIN_RATE..
// CHIP_MAX_RATE, audio/chip_voice.h); volume 0-127; pan 0 (left) to 127 (right), 64
// the centre; duty 0-6 (high for duty + 1 of 8 steps; noise ignores it); `noise` on channels 14-15, a square wave on 8-13. setChipChannel changes a
// playing channel (the DS sends only what changed).
void reserveChipChannels(uint16_t channels);
void startChipChannel(int channel, bool noise, int rate, int volume, int pan, int duty);
void setChipChannel(int channel, int rate, int volume, int pan, int duty);
void stopChipChannel(int channel);

// The microphone (DS and DSi; PC host: the default recording device): 8-bit signed samples at
// MIC_RATE, sampled only while on (it costs the ARM7 a timer interrupt per sample; on the DSi
// each one waits for the codec with interrupts off, about 60 us: 16384 Hz starved the ARM7 and
// hung it, 8192 leaves it half its time). While on,
// pollInput fills RawInput::micLevel. recordMic: the samples heard from now on also go to `to`,
// up to `capacity`, until recordMic(nullptr, 0); micRecorded() is how many so far (written from
// an interrupt on the DS: read it, don't cache it).
constexpr int MIC_RATE = 8192;
void setMicActive(bool on); // every frame
// The microphone was turned on and doesn't hear yet. On a DSi that takes a third of a second the first time,
// in which the ARM7 answers nobody: a card read made meanwhile stops the game until it is over.
bool micStarting();
void recordMic(int8_t *to, int capacity);
int micRecorded();
// 8-bit signed samples played as an effect (a recording): `count` samples (the DS plays whole
// words: a multiple of 4), made at `sampleRate`, volume 0-255, pan 0-255, rate 1024 = as made
// (6.10, as playEffect). The samples must stay put while it plays. A handle for stopEffect.
// SAMPLES_HEADER_BYTES before `samples` (4-aligned) are the platform's to write: the DS's Maxmod
// plays a sample from outside the soundbank only as a MAS file, its header right before the data.
constexpr int SAMPLES_HEADER_BYTES = 324;
int playSamples(int8_t *samples, int count, int sampleRate, int volume, int pan, int rate);

// The battery: bits 0-3 the level, 0-15 (DSi: measured; DS: 15 high or 3 low), bit 7 set while
// the charger is in. A round trip to the ARM7 on the DS (os::battery asks at most once a second).
int batteryLevel();
// The screens' backlight, 0 (off) to 5 (brightest); the console applies the nearest it has
// (DSi: 1-5; DS Lite: 2-5; DS: on or off) and this returns that. On a DSi it stays after power off.
int setBacklight(int level);

// Files in the ROM (NitroFS: read on demand, never loaded whole; docs/learning/streaming.html). The
// build packs build/nitrofs/ into the ROM; the PC host reads that folder (from the game's
// folder). `path` is relative to it ("sounds/theme.dls"). Read-only. A few files may be
// open at once (ROM_FILES); open returns -1 if there's no such file (or no free slot).
constexpr int ROM_FILES = 4;
int openRomFile(const char *path);
int readRomFile(int file, void *to, int bytes); // bytes read (fewer at the end)
bool seekRomFile(int file, uint32_t offset);    // from the file's start
void closeRomFile(int file);

// A game's own files in the ROM (platform/rom.h): the project's files/ folder, which the build copies to
// build/nitrofs/files/. `path` is from that folder ("" is the folder). Each call opens and closes the
// file itself and takes none of the ROM_FILES above: the engine's music, map and story may hold them all.
// Reads at most `capacity` bytes from byte `offset`; how many, or -1 (no such file).
int readGameFile(const char *path, uint32_t offset, uint8_t *out, int capacity);
int gameFileSize(const char *path); // in bytes, or -1
// Calls `each` once per entry of the folder (not "." or ".."); false if there's no such folder.
using FolderEntryFunction = void (*)(const char *name, bool isFolder, void *context);
bool listGameFolder(const char *path, FolderEntryFunction each, void *context);

// How much of the current frame has elapsed, in percent. Meaningful below 100.
int frameTimePercent();
// VBlanks since start (the DS: counted by its VBlank interrupt; the PC host: one per present,
// so it never drops a frame). Two or more between presents: a frame was dropped (frame_watch.h).
uint32_t vblankCount();

// A free-running high-resolution clock, for measuring how long code takes:
//     uint32_t t0 = platform::ticks();  ...  uint32_t us = platform::ticksToMicros(platform::ticks() - t0);
// It wraps around; differences are still right (unsigned arithmetic) for
// intervals up to about 2 minutes on the DS (33.5 MHz) and 4 seconds on the PC (1 GHz).
uint32_t ticks();
uint32_t ticksToMicros(uint32_t ticks);

// How long the last finished frame's 3D command list took to reach the geometry engine, in
// ticks: from its first DMA's start to its last's end (the DS; 0 on the PC). The send runs while
// the CPU waits for VBlank, so this is the 3D hardware's time, not the CPU's. A send still going
// when VBlank starts shows its picture a frame late.
uint32_t geometrySendTicks();

// One second's frame figures (frame_watch.h), once a second from app.cpp. A DS debug build sends
// them to the PC over Wi-Fi (docs/learning/remote-run.html). The DS also logs a line when the 3D hardware
// dropped polygons or drew a line late during the second (3D-17); the PC host shows those in its monitor.
void reportFrameSecond(int frames, int dropped, uint32_t meanMicros, uint32_t slowestMicros);

// What the 3D hardware says about its load, for measuring how much 3D a frame and a line can
// take (site/onboarding/3d.md). The DS reads its own registers: RAM_COUNT, RDLINES_COUNT and
// DISP3DCNT's two flags. The PC host fills what its model knows and leaves the timing unknown.
struct ThreeDLoad
{
    int polygons = 0; // polygons the hardware kept from the last list sent, of 2048 (the DS reads
                      // them when the last DMA ends, with up to 256 words still in the FIFO)
    int vertices = 0; // vertices kept, of 6144
    // The fewest lines the 3D engine's 48-line cache held ahead of the screen during the last
    // frame, 0-46 (RDLINES_COUNT). Near 0, more work on the busiest lines may draw them wrong.
    // -1 on the PC, which doesn't model the 3D engine's timing.
    int bufferedLines = -1;
    int busiestLine = 0; // the most polygons on one line of the last picture (the PC; 0 on the DS)
    // Since the last call: a line wasn't ready when the screen needed it (DISP3DCNT bit 12; never
    // on the PC), and polygons were dropped because polygon or vertex RAM was full (bit 13).
    bool lineUnderflow = false;
    bool ramOverflow = false;
};
// Reading clears the two flags.
ThreeDLoad threeDLoad();

// Box, position and vector tests (3D-17, docs/learning/phase-log.md "3D-17"), for culling and picking: runs
// `words` (packed like a GeometryList: matrix commands and tests, no vertices, no SWAP_BUFFERS) on the
// geometry engine at once and returns the last tests' results. The DS runs them on the real engine while
// it is idle, between VBlank and the frame's send; the engine keeps its matrices between calls, and the
// frame's list loads its own. ran false: the engine wasn't free (no 3D, or the last list's swap still
// waiting for VBlank): treat everything as visible. The PC hosts run a geometry engine model of their own.
GxTestResults runGeometryTests(const uint32_t *words, int count);

// The game's name (the Makefile's NAME), from a file the build generates for each
// game (build/game_name.cpp): engine objects are shared between games, so it can't
// be a compiler flag. Save folders and the PC host's window title use it.
extern const char *const gameName;

// Storage for save data (docs/learning/save-data.html): files in the game's own save
// folder (DSi / DS: <drive>/data/NAME/; PC: SDL's preference folder, or
// DUALITY_SAVE_DIR), named plainly ("save.sav"). The first call mounts the
// storage; without any (no SD card), it returns false and the file calls fail.
bool storageAvailable();
// Reads at most `capacity` bytes; returns how many, or -1 if there's no such file
// (or it can't be read). capacity 0 just asks whether it exists.
int readFile(const char *name, uint8_t *out, int capacity);
// Creates or replaces the file; true once all of it is written and the file closed.
bool writeFile(const char *name, const uint8_t *data, int size);
bool renameFile(const char *from, const char *to); // `to` must not exist (FAT's rule)
bool removeFile(const char *name);                 // true if it's gone, or never was

// Files anywhere on the card (save/card.h), read only. `path` is from the card's root
// ("roms/nds/game.nds"; "" is the root). DSi / DS: the drive storageAvailable mounts
// ("sd:/" or "fat:/"); PC: the folder DUALITY_CARD_DIR names (the host's --card), else none.
// Reads at most `capacity` bytes from byte `offset`; how many, or -1 (no such file, or no card).
int readCardFile(const char *path, uint32_t offset, uint8_t *out, int capacity);
// Calls `each` once per entry of the folder (not "." or ".."), in the card's order; false if
// there's no such folder.
bool listCardFolder(const char *path, FolderEntryFunction each, void *context);
// Creates or replaces the file at `path` (its folder must exist): all of it goes to "<path>.new"
// first, then the old file is removed and the new one renamed into place. True once it is there.
// A failed write leaves the old file as it was, and a power cut between the last two steps leaves
// "<path>.new" with the whole new content.
bool writeCardFile(const char *path, const uint8_t *data, int size);
// The card's root as other programs name it: "sd:/" (a DSi's SD card) or "fat:/" (a flashcart).
// PC host: "sd:/". "" when there's no card.
const char *cardRoot();

// Starts the .nds file at `path` (from the card's root) and quits (os.h, os::startProgram).
// Returns only when it can't, with the reason. DS / DSi: through the loader TWiLight Menu++ left
// in RAM (nds/dsi_link/resident_loader.h), in builds with START_PROGRAMS=1. PC host: says which
// program it would start, then quits.
const char *startProgram(const char *path);

// Puts Unlaunch's autoload block (unlaunch_autoload.h, already filled) at 0x02000800 and
// restarts the console (os.h, os::rebootInto). Returns only when it can't, with the reason.
// DSi: a warm reset through the power-management chip. DS: can't. PC host: says which program
// it would start, then quits.
const char *rebootWithAutoload(const uint8_t *block);

// Puts the DSi's warm-boot block (dsi_launcher_param.h, already filled) at 0x02000300 and
// restarts the console (os.h, os::startSystemSettings). Returns only when it can't, with the
// reason. DSi, built with DSI_SYSTEM=1: a warm reset by duality's ARM7 program. PC host: says
// which title it would start, then quits.
const char *rebootWithLauncherParam(const uint8_t *block);

// The DSi's wireless hardware (os.h, os::wirelessOn / os::setWirelessOn). nullptr on success,
// else the reason. DSi, built with DSI_SYSTEM=1: MCU register 0x30 through duality's ARM7
// program. PC host: a flag that starts on.
const char *readWirelessOn(bool &on);
const char *setWirelessOn(bool on);

// The console (os.h). readSettings fills what it knows (DS: the firmware's user
// settings, waiting the frame or two the ARM7 takes to read them; PC: the account's
// name and the locale) and leaves the rest. localTime is the clock now.
void readSettings(os::Settings &out);
os::DateTime localTime();
// Sleep until the lid opens (DS: the console's sleep mode; PC host: until F3 opens
// the simulated lid, with the sound paused). Called between frames.
void sleepUntilLidOpens();
// The DSi's power button (pollInput's RawInput::powerPressed): the game has had onPowerButton(),
// so the press may go on (DS: the ARM7 resets or powers off; PC host: it quits). Called between frames.
void powerButtonHandled();

// Write `state` into the hardware's RAM copies, wait for the start of the
// next VBlank, then copy them into the hardware. Background maps are copied
// only when they differ from the ones last shown.
void present(const DisplayState &state);

// An idle frame (nodes/tree/idle_frames.h): wait for the next VBlank and keep the picture. Nothing is
// copied; the 2D engines redraw from VRAM each refresh, and the 3D engine draws its last list again.
void presentIdle();

// Whether every frame must run: the 3D picture is captured each frame (dual-screen 3D, SubViewports,
// multipass), and the captures alternate between pictures, so a left-out frame would freeze half of them. Also
// the frame after a 3D list that wasn't sent (three_d/late_swap.h), whose picture would never be shown.
bool needsEveryFrame();

} // namespace platform
