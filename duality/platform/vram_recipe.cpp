#include "duality/platform/vram_recipe.h"

#include <cstdio>
#include <initializer_list>

namespace {

constexpr int KB = 1024;
enum Bank : int
{
    A,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I
};

constexpr int BANK_BYTES[VRAM_BANK_COUNT] = {128 * KB, 128 * KB, 128 * KB, 128 * KB, 64 * KB,
                                             16 * KB,  16 * KB,  32 * KB,  16 * KB};
// LCDC: each bank's own address while the CPU has it.
constexpr uint32_t CPU_ADDRESS[VRAM_BANK_COUNT] = {0x06800000, 0x06820000, 0x06840000, 0x06860000, 0x06880000,
                                                   0x06890000, 0x06894000, 0x06898000, 0x068A0000};

const char *const USE_NAMES[BANK_USE_COUNT] = {"Off",
                                               "Cpu",
                                               "MainBg",
                                               "MainSprites",
                                               "SubBg",
                                               "SubSprites",
                                               "Textures",
                                               "TexturePalettes",
                                               "MainBgExtPalettes",
                                               "MainSpriteExtPalettes",
                                               "SubBgExtPalettes",
                                               "SubSpriteExtPalettes",
                                               "MainCapture",
                                               "SubCapture",
                                               "ViewportCapture",
                                               "MultipassCapture"};

// What a bank allows (GBATEK, "DS Memory Control - VRAM"): the MST value of each use and the
// largest offset; mst -1: not allowed.
struct UseRule
{
    int8_t mst = -1;
    uint8_t maxOffset = 0;
};

UseRule ruleFor(int bank, BankUse use)
{
    if (use == BankUse::Cpu)
        return {0, 0};
    // Display capture writes only into A-D. Mapped as at rest: MainCapture as main background
    // memory (the per-frame switch lends it to the CPU on the main engine's frames), SubCapture the CPU's.
    if (use == BankUse::MainCapture)
        return bank <= D ? UseRule{1, 3} : UseRule{};
    if (use == BankUse::SubCapture || use == BankUse::MultipassCapture)
        return bank <= D ? UseRule{0, 0} : UseRule{};
    if (use == BankUse::ViewportCapture) // at rest a texture slot; the CPU's on the viewports' frames
        return bank <= D ? UseRule{3, 3} : UseRule{};
    switch (bank)
    {
    case A:
    case B:
        switch (use)
        {
        case BankUse::MainBg:      return {1, 3};
        case BankUse::MainSprites: return {2, 1};
        case BankUse::Textures:    return {3, 3};
        default:                   return {};
        }
    case C:
    case D:
        switch (use)
        {
        case BankUse::MainBg:     return {1, 3};
        case BankUse::Textures:   return {3, 3};
        case BankUse::SubBg:      return bank == C ? UseRule{4, 0} : UseRule{};
        case BankUse::SubSprites: return bank == D ? UseRule{4, 0} : UseRule{};
        default:                  return {};
        }
    case E:
        switch (use)
        {
        case BankUse::MainBg:            return {1, 0};
        case BankUse::MainSprites:       return {2, 0};
        case BankUse::TexturePalettes:   return {3, 0};
        case BankUse::MainBgExtPalettes: return {4, 0};
        default:                         return {};
        }
    case F:
    case G:
        switch (use)
        {
        case BankUse::MainBg:                return {1, 3};
        case BankUse::MainSprites:           return {2, 3};
        case BankUse::TexturePalettes:       return {3, 3};
        case BankUse::MainBgExtPalettes:     return {4, 1};
        case BankUse::MainSpriteExtPalettes: return {5, 0};
        default:                             return {};
        }
    case H:
        switch (use)
        {
        case BankUse::SubBg:            return {1, 0};
        case BankUse::SubBgExtPalettes: return {2, 0};
        default:                        return {};
        }
    case I:
        switch (use)
        {
        case BankUse::SubBg:                return {1, 0};
        case BankUse::SubSprites:           return {2, 0};
        case BankUse::SubSpriteExtPalettes: return {3, 0};
        default:                            return {};
        }
    default: return {};
    }
}

// Where a bank sits in its use's memory, in bytes from that memory's start (its own address
// space per use: main BG from 0x06000000, texture slots 0-3, palette slots, ...). Off and Cpu
// sit nowhere (length 0).
struct Placement
{
    int start = 0, length = 0;
};

Placement placementOf(int bank, const BankSetting &s)
{
    const int o = s.offset;
    const int small = (o & 1) * 16 * KB + (o >> 1) * 64 * KB; // F and G's 16 KB steps
    switch (s.use)
    {
    case BankUse::MainBg:
        return bank <= D ? Placement{o * 128 * KB, 128 * KB} : bank == E ? Placement{0, 64 * KB} : Placement{small, 16 * KB};
    case BankUse::MainCapture: return {o * 128 * KB, 128 * KB}; // in main background memory
    case BankUse::MainSprites:
        return bank <= B ? Placement{(o & 1) * 128 * KB, 128 * KB} : bank == E ? Placement{0, 64 * KB}
                                                                                : Placement{small, 16 * KB};
    case BankUse::SubBg:      return bank == C ? Placement{0, 128 * KB} : bank == H ? Placement{0, 32 * KB} : Placement{32 * KB, 16 * KB};
    case BankUse::SubSprites: return bank == D ? Placement{0, 128 * KB} : Placement{0, 16 * KB};
    case BankUse::Textures:   return {o * 128 * KB, 128 * KB};
    case BankUse::TexturePalettes:
        return bank == E ? Placement{0, 64 * KB} : Placement{((o & 1) + (o >> 1) * 4) * 16 * KB, 16 * KB};
    case BankUse::MainBgExtPalettes:     return bank == E ? Placement{0, 32 * KB} : Placement{(o & 1) * 16 * KB, 16 * KB};
    case BankUse::MainSpriteExtPalettes: return {0, 8 * KB};
    case BankUse::SubBgExtPalettes:      return {0, 32 * KB};
    case BankUse::SubSpriteExtPalettes:  return {0, 8 * KB};
    default:                             return {};
    }
}

// The bytes of `use`'s memory mapped without a gap from its start, at most `cap`.
int contiguousBytes(const VramRecipe &r, BankUse use, int cap)
{
    int end = 0;
    for (bool grew = true; grew && end < cap;)
    {
        grew = false;
        for (int b = 0; b < VRAM_BANK_COUNT; b++)
            if (r.banks[b].use == use)
            {
                const Placement p = placementOf(b, r.banks[b]);
                if (p.start == end && p.length > 0)
                {
                    end += p.length;
                    grew = true;
                }
            }
    }
    return end < cap ? end : cap;
}

bool uses(const VramRecipe &r, BankUse use)
{
    for (const BankSetting &s : r.banks)
        if (s.use == use)
            return true;
    return false;
}

// Extended background palette slots (8 KB each) a bank holds: a bit per slot.
uint8_t bgExtSlots(int bank, const BankSetting &s)
{
    if (s.use == BankUse::MainBgExtPalettes)
        return bank == E ? 0x0F : (s.offset & 1) ? 0x0C : 0x03;
    if (s.use == BankUse::SubBgExtPalettes)
        return 0x0F;
    return 0;
}

constexpr BankSetting off{};
constexpr BankSetting use(BankUse u, int offset = 0) { return BankSetting{u, uint8_t(offset)}; }

} // namespace

// --- The built-in recipes (docs/learning/phase-log.md "Phase 19": the table R0-R3) ------------------------

VramRecipe VramRecipe::twoD()
{
    return {{use(BankUse::MainSprites), use(BankUse::MainBg), use(BankUse::SubBg), use(BankUse::SubSprites), off,
             use(BankUse::MainSpriteExtPalettes), use(BankUse::MainBgExtPalettes, 1), use(BankUse::SubBgExtPalettes),
             use(BankUse::SubSpriteExtPalettes)}};
}

VramRecipe VramRecipe::threeD()
{
    return {{use(BankUse::Textures, 0), use(BankUse::MainBg), use(BankUse::SubBg), use(BankUse::SubSprites),
             use(BankUse::MainSprites), use(BankUse::MainSpriteExtPalettes), use(BankUse::TexturePalettes),
             use(BankUse::SubBgExtPalettes), use(BankUse::SubSpriteExtPalettes)}};
}

VramRecipe VramRecipe::bigTextures3D()
{
    return {{use(BankUse::Textures, 0), use(BankUse::Textures, 1), use(BankUse::SubBg), use(BankUse::SubSprites),
             use(BankUse::MainBg), use(BankUse::MainSprites), use(BankUse::TexturePalettes),
             use(BankUse::SubBgExtPalettes), use(BankUse::SubSpriteExtPalettes)}};
}

VramRecipe VramRecipe::allVram3D()
{
    return {{use(BankUse::Textures, 0), use(BankUse::Textures, 1), use(BankUse::Textures, 2),
             use(BankUse::Textures, 3), use(BankUse::TexturePalettes), use(BankUse::MainBg), use(BankUse::MainSprites),
             use(BankUse::SubBg), use(BankUse::SubSprites)}};
}

// Dual-screen 3D without swapping the engines' screens (3D-15; hardware_probes/dual_3d proved it): B holds
// the main engine's picture (main background memory at 128 KB, past E's 64 KB of layers), C the
// sub engine's; the sub engine's background memory is H + I (48 KB: labels fit), its 3D line in it.
VramRecipe VramRecipe::dual3D()
{
    return {{use(BankUse::Textures, 0), use(BankUse::MainCapture, 1), use(BankUse::SubCapture), use(BankUse::SubSprites),
             use(BankUse::MainBg), use(BankUse::MainSprites), use(BankUse::TexturePalettes), use(BankUse::SubBg),
             use(BankUse::SubBg)}};
}

// SubViewports (3D-16): dual3D's 2D memory, with C holding the viewports' pictures (texture slot 1 on the scene's
// frames) instead of the sub engine's.
VramRecipe VramRecipe::viewport3D()
{
    return {{use(BankUse::Textures, 0), use(BankUse::MainCapture, 1), use(BankUse::ViewportCapture, 1),
             use(BankUse::SubSprites), use(BankUse::MainBg), use(BankUse::MainSprites), use(BankUse::TexturePalettes),
             use(BankUse::SubBg), use(BankUse::SubBg)}};
}

// 3D with the echo (3D-16): R1 with D spare for the echo's capture; the sub engine's sprites move to I (16 KB).
VramRecipe VramRecipe::echo3D()
{
    return {{use(BankUse::Textures, 0), use(BankUse::MainBg), use(BankUse::SubBg), use(BankUse::Cpu),
             use(BankUse::MainSprites), use(BankUse::MainSpriteExtPalettes), use(BankUse::TexturePalettes),
             use(BankUse::SubBgExtPalettes), use(BankUse::SubSprites)}};
}

// Multipass (3D-16; hardware_probes/multipass proved it): C and D take turns at main background memory's
// 128 KB as BG2's bitmap, the picture being captured in the other; B gives the main engine 128 KB of layers
// below them, E 64 KB of sprites; the sub engine keeps dual3D's 48 KB of background and no sprites.
VramRecipe VramRecipe::multipass3D()
{
    return {{use(BankUse::Textures, 0), use(BankUse::MainBg), use(BankUse::MainCapture, 1),
             use(BankUse::MultipassCapture), use(BankUse::MainSprites), use(BankUse::MainSpriteExtPalettes),
             use(BankUse::TexturePalettes), use(BankUse::SubBg), use(BankUse::SubBg)}};
}

const NamedRecipe *builtInRecipes()
{
    static const NamedRecipe recipes[BUILT_IN_RECIPE_COUNT] = {{"2D", VramRecipe::twoD()},
                                                               {"3D", VramRecipe::threeD()},
                                                               {"3DBigTextures", VramRecipe::bigTextures3D()},
                                                               {"3DAllVram", VramRecipe::allVram3D()},
                                                               {"3DDual", VramRecipe::dual3D()},
                                                               {"3DViewport", VramRecipe::viewport3D()},
                                                               {"3DEcho", VramRecipe::echo3D()},
                                                               {"3DMultipass", VramRecipe::multipass3D()}};
    return recipes;
}

const char *builtInRecipeName(const VramRecipe &recipe)
{
    for (int i = 0; i < BUILT_IN_RECIPE_COUNT; i++)
        if (builtInRecipes()[i].recipe == recipe)
            return builtInRecipes()[i].name;
    return nullptr;
}

char bankLetter(int bank) { return char('A' + bank); }

const char *bankUseName(BankUse use) { return unsigned(use) < BANK_USE_COUNT ? USE_NAMES[int(use)] : "?"; }

// --- Validation ------------------------------------------------------------------------------------

bool recipeProblem(const VramRecipe &r, char *why, int whySize)
{
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
    {
        const BankSetting &s = r.banks[b];
        if (s.use == BankUse::Off)
            continue;
        const UseRule rule = ruleFor(b, s.use);
        if (rule.mst < 0)
        {
            char allowed[160] = "";
            int n = 0;
            for (int u = 1; u < BANK_USE_COUNT; u++)
                if (ruleFor(b, BankUse(u)).mst >= 0)
                    n += std::snprintf(allowed + n, sizeof allowed - size_t(n), "%s%s", n ? ", " : "", USE_NAMES[u]);
            std::snprintf(why, size_t(whySize), "bank %c can't be %s (it can be Off, %s)", bankLetter(b),
                          bankUseName(s.use), allowed);
            return true;
        }
        if (s.offset > rule.maxOffset)
        {
            std::snprintf(why, size_t(whySize), "bank %c: %s takes offset 0-%d, not %d", bankLetter(b),
                          bankUseName(s.use), rule.maxOffset, s.offset);
            return true;
        }
    }
    for (int a = 0; a < VRAM_BANK_COUNT; a++)
        for (int b = a + 1; b < VRAM_BANK_COUNT; b++)
        {
            if (r.banks[a].use != r.banks[b].use)
                continue;
            const Placement p = placementOf(a, r.banks[a]), q = placementOf(b, r.banks[b]);
            if (p.length > 0 && q.length > 0 && p.start < q.start + q.length && q.start < p.start + p.length)
            {
                std::snprintf(why, size_t(whySize), "banks %c and %c overlap in %s memory (give them other offsets)",
                              bankLetter(a), bankLetter(b), bankUseName(r.banks[a].use));
                return true;
            }
        }
    if (uses(r, BankUse::Textures) && !uses(r, BankUse::TexturePalettes))
    {
        std::snprintf(why, size_t(whySize), "texture banks need a TexturePalettes bank (E, F or G)");
        return true;
    }
    for (BankUse u : {BankUse::MainBg, BankUse::MainSprites, BankUse::SubBg, BankUse::SubSprites})
        if (uses(r, u) && contiguousBytes(r, u, 1 << 30) == 0)
        {
            std::snprintf(why, size_t(whySize), "%s memory must start at its beginning (offset 0): the hardware "
                                                "counts tiles from there", bankUseName(u));
            return true;
        }
    int mainCaptures = 0, subCaptures = 0, viewportCaptures = 0, multipassCaptures = 0;
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
    {
        mainCaptures += r.banks[b].use == BankUse::MainCapture;
        subCaptures += r.banks[b].use == BankUse::SubCapture;
        viewportCaptures += r.banks[b].use == BankUse::ViewportCapture;
        multipassCaptures += r.banks[b].use == BankUse::MultipassCapture;
        if (r.banks[b].use == BankUse::ViewportCapture)
            for (int o = 0; o < VRAM_BANK_COUNT; o++)
                if (r.banks[o].use == BankUse::Textures && r.banks[o].offset == r.banks[b].offset)
                {
                    std::snprintf(why, size_t(whySize), "banks %c (ViewportCapture) and %c (Textures) are both texture "
                                  "slot %d (give one another offset)", bankLetter(b), bankLetter(o), r.banks[b].offset);
                    return true;
                }
        if (r.banks[b].use != BankUse::MainCapture)
            continue;
        const Placement p = placementOf(b, r.banks[b]);
        for (int o = 0; o < VRAM_BANK_COUNT; o++)
            if (r.banks[o].use == BankUse::MainBg)
            {
                const Placement q = placementOf(o, r.banks[o]);
                if (p.start < q.start + q.length && q.start < p.start + p.length)
                {
                    std::snprintf(why, size_t(whySize), "banks %c (MainCapture) and %c (MainBg) overlap in main "
                                  "background memory (give %c another offset)", bankLetter(b), bankLetter(o), bankLetter(b));
                    return true;
                }
            }
    }
    if ((subCaptures > 0) + (viewportCaptures > 0) + (multipassCaptures > 0) > 1)
    {
        std::snprintf(why, size_t(whySize), "dual-screen 3D (SubCapture), SubViewports (ViewportCapture) and "
                                            "multipass (MultipassCapture) can't share the 3D engine: each takes "
                                            "its turns at it; use one of them");
        return true;
    }
    if (multipassCaptures > 0)
    {
        if (multipassCaptures == 1 && mainCaptures == 1)
            return false;
        std::snprintf(why, size_t(whySize), "multipass takes one MainCapture bank and one MultipassCapture bank "
                                            "(they take turns showing the picture)");
        return true;
    }
    if (mainCaptures > 1 || subCaptures > 1 || mainCaptures != subCaptures)
        if (viewportCaptures == 0)
        {
            std::snprintf(why, size_t(whySize), "dual-screen 3D takes one MainCapture bank and one SubCapture bank");
            return true;
        }
    if (viewportCaptures > 1 || (viewportCaptures == 1 && mainCaptures != 1))
    {
        std::snprintf(why, size_t(whySize), "SubViewports take one ViewportCapture bank and one MainCapture bank "
                                            "(the scene's picture, shown while a viewport is drawn)");
        return true;
    }
    return false;
}

// --- What a recipe gives ---------------------------------------------------------------------------

VramAssignment assignVram(const VramRecipe &r)
{
    VramAssignment out;
    EngineVram &main = out.engines[int(Engine::Main)], &sub = out.engines[int(Engine::Sub)];
    main.mainEngine = true;
    main.bgBytes = contiguousBytes(r, BankUse::MainBg, 128 * KB);
    main.spriteBytes = contiguousBytes(r, BankUse::MainSprites, 128 * KB);
    sub.bgBytes = contiguousBytes(r, BankUse::SubBg, 128 * KB);
    sub.spriteBytes = contiguousBytes(r, BankUse::SubSprites, 128 * KB);
    main.spriteExtPalettes = uses(r, BankUse::MainSpriteExtPalettes);
    sub.spriteExtPalettes = uses(r, BankUse::SubSpriteExtPalettes);
    main.draws3D = true;
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
    {
        const BankSetting &s = r.banks[b];
        (s.use == BankUse::SubBgExtPalettes ? sub : main).bgExtPaletteSlots |= bgExtSlots(b, s);
        if (s.use == BankUse::Textures)
            out.textureSlots |= uint8_t(1u << s.offset);
    }
    out.texturePaletteBytes = contiguousBytes(r, BankUse::TexturePalettes, 96 * KB);
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
        if (r.banks[b].use == BankUse::MainCapture)
        {
            out.capture.mainBank = int8_t(b);
            out.capture.mainBitmapBase = uint8_t(placementOf(b, r.banks[b]).start / (16 * KB));
        }
        else if (r.banks[b].use == BankUse::SubCapture)
            out.capture.subBank = int8_t(b);
        else if (r.banks[b].use == BankUse::ViewportCapture)
        {
            out.capture.viewportBank = int8_t(b);
            out.capture.viewportSlot = r.banks[b].offset;
        }
        else if (r.banks[b].use == BankUse::MultipassCapture)
            out.capture.multipassBank = int8_t(b);
    main.bg2ShowsCapture = out.capture.mainBank >= 0;
    if (out.capture.dualScreen())
    {
        sub.bg2Draws3D = true;
        sub.draws3D = true;
    }

    // The echo: a spare A-D bank; else the main sprites in one 128 KB bank, and E free to stand in for it.
    for (int b = A; b <= D; b++)
        if (r.banks[b].use == BankUse::Cpu)
        {
            out.echo = EchoLoan{int8_t(b), -1};
            return out;
        }
    int spriteBanks = 0, spriteBank = -1;
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
        if (r.banks[b].use == BankUse::MainSprites)
        {
            spriteBanks++;
            spriteBank = b;
        }
    if (spriteBanks == 1 && spriteBank <= D && r.banks[spriteBank].offset == 0 && r.banks[E].use == BankUse::Off)
        out.echo = EchoLoan{int8_t(spriteBank), int8_t(E)};
    return out;
}

ExtPaletteHome extPaletteHome(const VramRecipe &r, BankUse use, int slot)
{
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
    {
        const BankSetting &s = r.banks[b];
        if (s.use != use)
            continue;
        if (use == BankUse::MainSpriteExtPalettes || use == BankUse::SubSpriteExtPalettes)
            return {b, 0};
        const uint8_t slots = bgExtSlots(b, s);
        if (slots & (1u << slot))
        {
            const int first = (slots & 1) ? 0 : 2; // E and H hold slots 0-3; F / G two of them
            return {b, (slot - first) * 8 * KB};
        }
    }
    return {};
}

VramHome vramHome(const VramRecipe &r, BankUse use, int32_t offset)
{
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
    {
        if (r.banks[b].use != use)
            continue;
        const Placement p = placementOf(b, r.banks[b]);
        if (offset >= p.start && offset < p.start + p.length)
            return {b, offset - p.start, p.start + p.length - offset};
    }
    return {};
}

uint8_t bankControl(int bank, const BankSetting &s)
{
    if (s.use == BankUse::Off)
        return 0;
    const UseRule rule = ruleFor(bank, s.use);
    return uint8_t(0x80u | unsigned(rule.mst < 0 ? 0 : rule.mst) | unsigned(s.offset & 3) << 3);
}

uint32_t bankCpuAddress(int bank) { return CPU_ADDRESS[bank]; }

int bankBytes(int bank) { return BANK_BYTES[bank]; }
