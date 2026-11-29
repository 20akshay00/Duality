// The VRAM recipe (platform/vram_recipe.h): the built-in recipes, what each gives the users of
// video memory, the hardware's rules a game's own recipe must pass, and the register values.

#include "duality/platform/vram_recipe.h"
#include "tests/check.h"

#include <cstring>
#include <string>

namespace {
constexpr int KB = 1024;
enum : int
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
const EngineVram &mainOf(const VramAssignment &v) { return v.engines[int(Engine::Main)]; }
const EngineVram &subOf(const VramAssignment &v) { return v.engines[int(Engine::Sub)]; }
std::string problemOf(const VramRecipe &r)
{
    char why[200] = "";
    return recipeProblem(r, why, int(sizeof why)) ? why : "";
}
} // namespace

TEST(every_built_in_recipe_passes_the_rules_and_has_a_name)
{
    for (int i = 0; i < BUILT_IN_RECIPE_COUNT; i++)
    {
        const NamedRecipe &r = builtInRecipes()[i];
        CHECK(problemOf(r.recipe).empty());
        CHECK(std::strcmp(builtInRecipeName(r.recipe), r.name) == 0);
    }
    VramRecipe own = VramRecipe::twoD();
    own.banks[E] = BankSetting{BankUse::Cpu, 0};
    CHECK(builtInRecipeName(own) == nullptr);
}

TEST(the_2d_recipe_gives_what_the_engine_had_before)
{
    const VramAssignment v = assignVram(VramRecipe::twoD());
    CHECK(mainOf(v).bgBytes == 128 * KB && mainOf(v).spriteBytes == 128 * KB);
    CHECK(subOf(v).bgBytes == 128 * KB && subOf(v).spriteBytes == 128 * KB);
    CHECK(mainOf(v).bgExtPaletteSlots == 0x0C && subOf(v).bgExtPaletteSlots == 0x0F); // G: slots 2-3; H: 0-3
    CHECK(mainOf(v).spriteExtPalettes && subOf(v).spriteExtPalettes);
    CHECK(v.textureSlots == 0 && v.texturePaletteBytes == 0);
    CHECK(v.echo.possible() && v.echo.captureBank == A && v.echo.standInBank == E);
}

TEST(the_3d_recipes_give_2d_less)
{
    const VramAssignment one = assignVram(VramRecipe::threeD());
    CHECK(mainOf(one).bgBytes == 128 * KB && mainOf(one).spriteBytes == 64 * KB);
    CHECK(mainOf(one).bgExtPaletteSlots == 0 && mainOf(one).spriteExtPalettes);
    CHECK(subOf(one).bgBytes == 128 * KB && subOf(one).spriteBytes == 128 * KB);
    CHECK(one.textureSlots == 0x1 && one.texturePaletteBytes == 16 * KB && !one.echo.possible());

    const VramAssignment big = assignVram(VramRecipe::bigTextures3D());
    CHECK(mainOf(big).bgBytes == 64 * KB && mainOf(big).spriteBytes == 16 * KB);
    CHECK(mainOf(big).bgExtPaletteSlots == 0 && !mainOf(big).spriteExtPalettes);
    CHECK(big.textureSlots == 0x3);

    const VramAssignment all = assignVram(VramRecipe::allVram3D());
    CHECK(mainOf(all).bgBytes == 16 * KB && mainOf(all).spriteBytes == 16 * KB);
    CHECK(subOf(all).bgBytes == 32 * KB && subOf(all).spriteBytes == 16 * KB);
    CHECK(!subOf(all).spriteExtPalettes && subOf(all).bgExtPaletteSlots == 0);
    CHECK(all.textureSlots == 0xF && all.texturePaletteBytes == 64 * KB);
}

TEST(a_recipe_that_breaks_the_hardware_rules_is_refused_with_the_reason)
{
    VramRecipe r = VramRecipe::twoD();
    r.banks[C] = BankSetting{BankUse::MainSprites, 0}; // C can't hold sprites of the main engine
    CHECK(problemOf(r).find("bank C can't be MainSprites") != std::string::npos);

    r = VramRecipe::twoD();
    r.banks[A].offset = 2; // main sprites: offset 0 or 1
    CHECK(problemOf(r).find("offset 0-1") != std::string::npos);

    r = VramRecipe::twoD();
    r.banks[A] = BankSetting{BankUse::MainBg, 0}; // over bank B
    CHECK(problemOf(r).find("banks A and B overlap in MainBg") != std::string::npos);

    r = VramRecipe::threeD();
    r.banks[G] = BankSetting{BankUse::Off, 0}; // textures without palettes
    CHECK(problemOf(r).find("TexturePalettes") != std::string::npos);

    r = VramRecipe::allVram3D();
    r.banks[H] = BankSetting{BankUse::Off, 0};
    r.banks[I] = BankSetting{BankUse::SubBg, 0}; // bank I alone sits at 32 KB of the sub engine's backgrounds
    CHECK(problemOf(r).find("SubBg memory must start") != std::string::npos);

    // A game's own that keeps the rules: textures in D, palettes in F's first slot.
    r = VramRecipe::twoD();
    r.banks[D] = BankSetting{BankUse::Textures, 3};
    r.banks[F] = BankSetting{BankUse::TexturePalettes, 0};
    CHECK(problemOf(r).empty());
    CHECK(subOf(assignVram(r)).spriteBytes == 0 && assignVram(r).textureSlots == 0x8);
}

TEST(contiguous_banks_add_up_and_the_cap_holds)
{
    VramRecipe r = VramRecipe::allVram3D();
    r.banks[G] = BankSetting{BankUse::MainBg, 1}; // F at 0-16 KB, G at 16-32 KB
    CHECK(problemOf(r).empty());
    CHECK(mainOf(assignVram(r)).bgBytes == 32 * KB && mainOf(assignVram(r)).spriteBytes == 0);
    r = VramRecipe::twoD();
    r.banks[C] = BankSetting{BankUse::MainBg, 1}; // B + C: 256 KB, capped at what layoutVram uses
    CHECK(problemOf(r).empty() && mainOf(assignVram(r)).bgBytes == 128 * KB);
}

TEST(extended_palettes_are_found_where_the_recipe_puts_them)
{
    const VramRecipe r = VramRecipe::twoD();
    ExtPaletteHome h = extPaletteHome(r, BankUse::MainBgExtPalettes, 2);
    CHECK(h.bank == G && h.byteOffset == 0);
    h = extPaletteHome(r, BankUse::MainBgExtPalettes, 3);
    CHECK(h.bank == G && h.byteOffset == 8 * KB);
    CHECK(extPaletteHome(r, BankUse::MainBgExtPalettes, 0).bank == -1);
    h = extPaletteHome(r, BankUse::SubBgExtPalettes, 2);
    CHECK(h.bank == H && h.byteOffset == 16 * KB);
    CHECK(extPaletteHome(r, BankUse::MainSpriteExtPalettes, 0).bank == F);
    CHECK(extPaletteHome(r, BankUse::SubSpriteExtPalettes, 0).bank == I);
    CHECK(extPaletteHome(VramRecipe::threeD(), BankUse::MainBgExtPalettes, 2).bank == -1);
}

TEST(bank_registers_match_the_values_the_2d_engine_wrote)
{
    // What libnds's VRAM_*_ settings are (enable | MST | OFS << 3), as platform/nds wrote them before.
    const VramRecipe r = VramRecipe::twoD();
    const uint8_t expected[VRAM_BANK_COUNT] = {0x82, 0x81, 0x84, 0x84, 0x00, 0x85, 0x8C, 0x82, 0x83};
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
        CHECK(bankControl(b, r.banks[b]) == expected[b]);
    CHECK(bankControl(A, BankSetting{BankUse::Textures, 0}) == 0x83);
    CHECK(bankControl(B, BankSetting{BankUse::Textures, 1}) == 0x8B);
    CHECK(bankControl(E, BankSetting{BankUse::MainSprites, 0}) == 0x82); // the echo's stand-in
    CHECK(bankCpuAddress(A) == 0x06800000 && bankCpuAddress(I) == 0x068A0000);
}
