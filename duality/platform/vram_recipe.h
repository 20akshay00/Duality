// The VRAM recipe (docs/learning/3d.html, section 5; architecture.md "Phase 19"): what each of the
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
};
constexpr int BANK_USE_COUNT = 14;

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
};

// The built-in recipes by the names files use ("2D", "3D", "3DBigTextures", "3DAllVram", "3DDual").
struct NamedRecipe
{
    const char *name;
    VramRecipe recipe;
};
constexpr int BUILT_IN_RECIPE_COUNT = 5;
const NamedRecipe *builtInRecipes(); // BUILT_IN_RECIPE_COUNT of them
const char *builtInRecipeName(const VramRecipe &recipe); // nullptr: not a built-in one

// Bank letters and use names, as files and messages write them.
char bankLetter(int bank);           // 'A'..'I'
const char *bankUseName(BankUse use); // "MainSprites", ...

// Why a recipe can't be used (the hardware's rules), written into `why`; false if it can.
// Checks: each bank's use and offset are ones that bank allows; no two banks overlap in the
// same memory; texture banks come with a texture palette bank; background memory starts at
// the start of its engine's address space (the layers count from there); dual-screen 3D has
// one MainCapture and one SubCapture bank or neither, the MainCapture clear of main BG memory.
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
    // Dual-screen 3D (DualCapture below): the main engine's BG2 shows its 3D picture on the sub
    // engine's frames, so its plan leaves BG2 Off; the sub engine's 3D layer is its BG2.
    bool bg2ShowsCapture = false;   // the main engine's
    bool bg2Draws3D = false;        // the sub engine's
};

// Dual-screen 3D: the recipe's two capture banks; -1: none (no dual-screen 3D).
struct DualCapture
{
    int8_t mainBank = -1;           // MainCapture
    int8_t subBank = -1;            // SubCapture
    uint8_t mainBitmapBase = 0;     // where the MainCapture bank sits in main background memory,
                                    // in 16 KB units (BG2's bitmap base)
    bool possible() const { return mainBank >= 0 && subBank >= 0; }
};

// Where the echo (ScreenEffects::echo) gets its bank: it captures into the main engine's
// sprite bank, in the CPU's hands, while a free 64 KB bank stands in for the sprites. -1: no
// echo with this recipe.
struct EchoLoan
{
    int8_t captureBank = -1;
    int8_t standInBank = -1;
    bool possible() const { return captureBank >= 0; }
};

struct VramAssignment
{
    EngineVram engines[ENGINE_COUNT];
    uint8_t textureSlots = 0;     // 128 KB texture slots: bit n for slot n
    int texturePaletteBytes = 0;  // texture palette memory, contiguous from its start
    EchoLoan echo;
    DualCapture dual;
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
