// The VRAM recipe (docs/learning/3d.html, section 5; docs/learning/phase-log.md "Phase 19"): what each of the
// console's nine VRAM banks (A-I) is for, and what that gives each user of video memory.
//
// The DS has 656 KB of VRAM in nine banks; each is mapped to one use at a time (main or sub
// engine backgrounds or sprites, 3D textures or texture palettes, extended palettes, or the
// CPU). 2D alone uses them one way (R0); 3D needs textures in A-D, so every 3D recipe gives
// 2D something up. A recipe is data: nine bank settings. The built-in ones are tables below;
// a game may write its own in project.json or a scene file, checked by validate().
//
// This file is the only place that knows bank letters. Users of VRAM ask assignVram() in
// their own terms ("how much sprite memory has the main engine", "has it extended background
// palettes for BG2"); only platform/nds turns a recipe into registers (bankControl), and the
// palette copies ask where a palette slot lives (extPaletteHome).

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

constexpr int VRAM_BANK_COUNT = 9; // A..I

// What a bank is for.
enum class BankUse : uint8_t
{
    Off,                   // not mapped: nothing reads or writes it
    Cpu,                   // the CPU's (LCDC): display capture writes here, the screen may show it
    MainBg,                // the main engine's background tiles, maps and bitmaps
    MainSprites,           // the main engine's sprite graphics
    SubBg,                 // the sub engine's background memory
    SubSprites,            // the sub engine's sprite graphics
    Textures,              // 3D textures (a 128 KB slot; offset: which)
    TexturePalettes,       // 3D texture palettes
    MainBgExtPalettes,     // the main engine's extended background palettes (Image layers)
    MainSpriteExtPalettes, // the main engine's extended sprite palettes (8bpp sprites)
    SubBgExtPalettes,      // the sub engine's
    SubSpriteExtPalettes,  // the sub engine's
    // Dual-screen 3D (3D-15, docs/learning/3d.html section 6): the 3D engine draws the two engines' scenes on
    // alternate frames, each picture captured into its own bank.
    MainCapture,           // the main engine's picture: captured into on its frames (the CPU's then),
                           // shown as its BG2 on the others (main background memory; offset: where)
    SubCapture,            // the sub engine's picture: captured into on its frames, always the CPU's;
                           // each line copied to the sub engine's BG2 in the HBlank before it is drawn
    // Render-to-texture (3D-16, docs/learning/3d.html section 6b): SubViewports' pictures, four 128 x 128 in the
    // bank, captured into on their frames (the CPU's then), a texture slot on the others (offset: which).
    // The main engine's picture goes into a MainCapture bank as with dual-screen 3D.
    ViewportCapture,
    // Multipass (3D-16, docs/learning/3d.html section 6b): one picture drawn in two halves on two frames,
    // captured into a bank while the other bank shows the last whole picture; the two banks swap at
    // each new picture. The MainCapture bank is one, this the other: the CPU's at rest, and in the
    // MainCapture bank's place in main background memory while it shows the picture.
    MultipassCapture,
};
constexpr int BANK_USE_COUNT = 16;

// One bank's setting: its use and the offset that says where in that use's memory it sits
// (0-3; what it means depends on the bank: GBATEK's "OFS").
struct BankSetting
{
    BankUse use = BankUse::Off;
    uint8_t offset = 0;
    bool operator==(const BankSetting &) const = default;
};

struct VramRecipe
{
    BankSetting banks[VRAM_BANK_COUNT];
    bool operator==(const VramRecipe &) const = default;

    // The built-in recipes (docs/learning/3d.html, section 5).
    static VramRecipe twoD();          // R0: 2D only; both engines get 128 KB of sprites and of backgrounds
    static VramRecipe threeD();        // R1: 3D on the main engine: one texture bank; its screen loses
                                       //     Image layers and half its sprites
    static VramRecipe bigTextures3D(); // R2: two texture banks (256 KB, 4x4 textures); the main engine
                                       //     keeps 64 KB of backgrounds, 16 KB of sprites, no ext palettes
    static VramRecipe allVram3D();     // R3: four texture banks; nearly no 2D left
    static VramRecipe dual3D();        // R7 (no swap): 3D on both screens at 30 fps each, 2D at 60; one texture
                                       //      bank; main BG2 and sub BG2 show the 3D, no ext palettes
    static VramRecipe viewport3D();    // R10: SubViewports drawn into textures (bank C); main BG2 shows the
                                       //      scene on their frames; dual3D's 2D memory
    static VramRecipe echo3D();        // R11: 3D (R1) with the echo: bank D is the echo's, the sub engine
                                       //      keeps 16 KB of sprites and no ext sprite palettes
    static VramRecipe multipass3D();   // R8: one 3D picture in two halves (4096 polygons at 30 fps); C and
                                       //      D take turns as main BG2; the sub engine has no sprites
};

// The built-in recipes by the names files use ("2D", "3D", "3DBigTextures", "3DAllVram", "3DDual",
// "3DViewport", "3DEcho", "3DMultipass").
struct NamedRecipe
{
    const char *name;
    VramRecipe recipe;
};
constexpr int BUILT_IN_RECIPE_COUNT = 8;
const NamedRecipe *builtInRecipes(); // BUILT_IN_RECIPE_COUNT of them
const char *builtInRecipeName(const VramRecipe &recipe); // nullptr: not a built-in one

// Bank letters and use names, as files and messages write them.
char bankLetter(int bank);           // 'A'..'I'
const char *bankUseName(BankUse use); // "MainSprites", ...

// Why a recipe can't be used (the hardware's rules), written into `why`; false if it can.
// Checks: each bank's use and offset are ones that bank allows; no two banks overlap in the
// same memory; texture banks come with a texture palette bank; background memory starts at
// the start of its engine's address space (the layers count from there); a MainCapture bank
// comes with one SubCapture (dual-screen 3D), one ViewportCapture (render-to-texture) or one
// MultipassCapture (multipass), no two of them, and lies clear of main BG memory; a ViewportCapture
// slot is clear of the texture banks.
bool recipeProblem(const VramRecipe &recipe, char *why, int whySize);

// --- What a recipe gives (assignVram) ----------------------------------------------------------

// One 2D engine's video memory.
struct EngineVram
{
    int bgBytes = 0;                // background memory from its start, contiguous (capped at 128 KB)
    int spriteBytes = 0;            // sprite graphics from its start, contiguous (capped at 128 KB)
    uint8_t bgExtPaletteSlots = 0;  // extended background palettes: bit n for slot n (BGn's)
    bool spriteExtPalettes = false; // the 16 extended sprite palettes (8bpp sprites)
    bool draws3D = false;           // its BG0 may show the 3D picture (the main engine only)
    // A MainCapture bank (CaptureBanks below): the main engine's BG2 shows its 3D picture on the
    // frames the 3D engine draws something else, so its plan leaves BG2 Off. With dual-screen 3D
    // the sub engine's 3D layer is its BG2.
    bool bg2ShowsCapture = false;   // the main engine's
    bool bg2Draws3D = false;        // the sub engine's
    bool mainEngine = false;        // the one that may have a Camera layer (platform/screen_plan.h)
};

// The recipe's display capture banks; -1: none.
struct CaptureBanks
{
    int8_t mainBank = -1;           // MainCapture
    int8_t subBank = -1;            // SubCapture
    int8_t viewportBank = -1;       // ViewportCapture
    int8_t multipassBank = -1;      // MultipassCapture
    uint8_t mainBitmapBase = 0;     // where the MainCapture bank sits in main background memory,
                                    // in 16 KB units (BG2's bitmap base)
    uint8_t viewportSlot = 0;       // the texture slot the ViewportCapture bank is on the scene's frames
    bool dualScreen() const { return mainBank >= 0 && subBank >= 0; }
    bool viewports() const { return mainBank >= 0 && viewportBank >= 0; }
    bool multipass() const { return mainBank >= 0 && multipassBank >= 0; }
};
constexpr int VIEWPORT_SIZE = 128;         // a SubViewport's picture, square (display capture's 128 x 128)
constexpr int VIEWPORT_COUNT = 4;          // in the ViewportCapture bank, 32 KB each
constexpr int VIEWPORT_BYTES = 32 * 1024;

// Where the echo (ScreenEffects::echo) gets its bank: it captures into a bank in the CPU's
// hands. The 2D recipe lends the main engine's sprite bank while a free 64 KB bank stands in for
// the sprites; a recipe with a spare A-D bank (use Cpu) gives that, with no stand-in. -1: none.
struct EchoLoan
{
    int8_t captureBank = -1;
    int8_t standInBank = -1;
    bool possible() const { return captureBank >= 0; }
};

struct VramAssignment
{
    EngineVram engines[ENGINE_COUNT];
    uint8_t textureSlots = 0;     // 128 KB texture slots: bit n for slot n (not the ViewportCapture's)
    int texturePaletteBytes = 0;  // texture palette memory, contiguous from its start
    EchoLoan echo;
    CaptureBanks capture;
};

VramAssignment assignVram(const VramRecipe &recipe);

// Where an extended palette slot lives: the bank and the byte offset in it; bank -1 if the
// recipe has no bank for it. `use` is one of the four *ExtPalettes; sprite ones have slot 0.
struct ExtPaletteHome
{
    int bank = -1;
    int byteOffset = 0;
};
ExtPaletteHome extPaletteHome(const VramRecipe &recipe, BankUse use, int slot);

// Where byte `offset` of a use's memory lives (Textures: the 512 KB address space of the four
// slots; TexturePalettes: palette memory): the bank, the byte offset in it, and how many of the
// bank's bytes follow from there (a copy past them continues in another bank). bank -1: the
// recipe maps nothing there. For the uploads into 3D memory, which lend the bank to the CPU.
struct VramHome
{
    int bank = -1;
    int byteOffset = 0;
    int bytesLeft = 0;
};
VramHome vramHome(const VramRecipe &recipe, BankUse use, int32_t offset);

// The bank's VRAMCNT byte for its setting (enable, MST, OFS), as the DS's register takes it;
// 0 for Off. BANK_CONTROL_CPU: the bank lent to the CPU (LCDC), for a copy into it.
uint8_t bankControl(int bank, const BankSetting &setting);
constexpr uint8_t BANK_CONTROL_CPU = 0x80;
// The bank's address while it is the CPU's (LCDC).
uint32_t bankCpuAddress(int bank);
int bankBytes(int bank);
