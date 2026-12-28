// The geometry engine's commands (platform/three_d/gx_command.h) and the frame's command list
// (platform/three_d/geometry_list.h): packing four commands to a word, the dummy parameter after a group
// ending on a command without parameters, the counters, and the checks that keep a list from
// locking the 3D hardware up.

#include "duality/core/math/linalg/transform3d.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/three_d/late_swap.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/vram_recipe.h"
#include "tests/check.h"

namespace {
constexpr int KB = 1024;

// GBATEK's examples, worked by hand.
static_assert(gxParameterCount(GxCommand::MatrixLoad4x3) == 12 && gxParameterCount(GxCommand::Shininess) == 32);
static_assert(gxParameterCount(GxCommand::End) == 0 && gxParameterCount(GxCommand::Vertex16) == 2);
static_assert(gxParameterCount(GxCommand(0x42)) == -1);
static_assert(gxVertex16XY(4096, -4096) == 0xF0001000u && gxVertex16Z(-1) == 0xFFFFu);
static_assert(gxNormal(4096, 0, -4096) == (511u | 0u << 10 | 0x200u << 20)); // 1.0 is one step short
static_assert(gxViewport(0, 0, 255, 191) == 0xBFFF0000u);
static_assert(gxSwap({true, true}) == 3 && gxSwap({}) == 0);
static_assert(gxClearColor(0x7FFF, 31, 63, true) == 0x3F1FFFFFu);
static_assert(gxPolygonAttributes({}) == (1u << 7 | 1u << 13 | 31u << 16)); // front faces, solid
static_assert(gxSideCode(8) == 0 && gxSideCode(128) == 4 && gxSideCode(1024) == 7);
static_assert(gxPaletteBase(64, 2) == 8 && gxPaletteBase(64, 3) == 4); // Palette4 counts 8-byte steps
static_assert(gxPolygons(GxPrimitive::TriangleStrip, 5) == 3 && gxPolygons(GxPrimitive::QuadStrip, 6) == 2);
static_assert(gxPrimitiveComplete(GxPrimitive::Quads, 8) && !gxPrimitiveComplete(GxPrimitive::Quads, 6));
static_assert(!gxPrimitiveComplete(GxPrimitive::QuadStrip, 5) && gxPrimitiveComplete(GxPrimitive::TriangleStrip, 0));
} // namespace

TEST(gx_texture_image_parameter)
{
    GxTextureImage t;
    t.offset = 0x20000 + 64; // slot 1, 64 bytes in
    t.width = 64;
    t.height = 16;
    t.format = 3; // Palette16
    t.colour0Transparent = true;
    const uint32_t p = gxTextureImage(t);
    CHECK((p & 0xFFFF) == (0x20000 + 64) / 8);
    CHECK(((p >> 16) & 3) == 3);  // repeat both
    CHECK(((p >> 20) & 7) == 3);  // 64 = 8 << 3
    CHECK(((p >> 23) & 7) == 1);  // 16
    CHECK(((p >> 26) & 7) == 3);
    CHECK(((p >> 29) & 1) == 1);
}

TEST(geometry_list_packs_four_commands_to_a_word)
{
    uint32_t words[64];
    GeometryList list(words, 64);
    list.begin(GxPrimitive::Triangles);
    list.color(0x001F);
    list.vertex({fx12(1), fx12(0), fx12(0)});
    list.vertex({fx12(0), fx12(1), fx12(0)});
    // One group: Begin, Color, Vertex16, Vertex16; then their parameters in order.
    CHECK(list.wordCount() == 1 + 1 + 1 + 2 + 2);
    CHECK(words[0] == (0x40u | 0x20u << 8 | 0x23u << 16 | 0x23u << 24));
    CHECK(words[1] == 0);           // Triangles
    CHECK(words[2] == 0x001F);      // red
    CHECK(words[3] == 0x00001000u); // x = 1, y = 0
    CHECK(words[4] == 0);           // z
    CHECK(words[5] == 0x10000000u); // x = 0, y = 1
    list.vertex({fx12(0), fx12(0), fx12(1)});
    CHECK(words[7] == 0x23u); // a new group, its command word after the last parameters
    CHECK(list.vertices() == 3 && list.polygons() == 1 && list.commands() == 5);
}

TEST(geometry_list_adds_a_dummy_after_a_group_ending_without_parameters)
{
    uint32_t words[64];
    GeometryList list(words, 64);
    list.matrixMode(GxMatrixMode::Projection);
    list.matrixIdentity(); // no parameters: the group's last command, so far
    list.matrixMode(GxMatrixMode::PositionVector);
    list.matrixPush();
    // Mode, Identity, Mode, Push: the group ends on Push (no parameters).
    CHECK(words[0] == (0x10u | 0x15u << 8 | 0x10u << 16 | 0x11u << 24));
    CHECK(list.wordCount() == 3); // command word, Mode's 0, Mode's 2
    list.matrixIdentity();        // the next group: the dummy first
    CHECK(list.wordCount() == 5);
    CHECK(words[3] == 0);       // Push's dummy parameter
    CHECK(words[4] == 0x15u);   // the next command word
    list.finish({});            // SwapBuffers in the same group: it has a parameter
    CHECK(words[4] == (0x15u | 0x50u << 8));
    CHECK(list.wordCount() == 6 && words[5] == 0);
    CHECK(list.finished());

    // A group of four commands ending on one with parameters needs no dummy.
    list.clear();
    list.matrixIdentity();
    list.matrixIdentity();
    list.matrixIdentity();
    list.matrixMode(GxMatrixMode::Position);
    list.matrixIdentity();
    CHECK(list.wordCount() == 3 && words[2] == 0x15u);
}

TEST(geometry_list_counts_polygons_and_matrices)
{
    uint32_t words[256];
    GeometryList list(words, 256);
    const Transform3D t;
    list.matrixLoad(t.toGx());
    CHECK(list.wordCount() == 1 + 12);
    CHECK(words[1] == 4096 && words[5] == 4096 && words[9] == 4096); // the identity basis
    list.begin(GxPrimitive::QuadStrip);
    for (int i = 0; i < 6; i++)
        list.vertex({fx12(i), fx12(0), fx12(0)});
    CHECK(list.polygons() == 2);
    list.end();
    list.begin(GxPrimitive::Triangles);
    for (int i = 0; i < 3; i++)
        list.vertex({fx12(0), fx12(i), fx12(0)});
    CHECK(list.polygons() == 3 && list.vertices() == 9);
    list.finish({false, true});
    CHECK(words[list.wordCount() - 1] == 2); // W-buffer
    list.clear();
    CHECK(list.empty() && list.polygons() == 0 && list.vertices() == 0 && !list.finished());
}

TEST(geometry_list_refuses_what_would_lock_the_hardware)
{
    uint32_t words[64];
    GeometryList list(words, 64);
    CHECK_PANICS(list.vertex({})); // outside Begin .. End
    list.begin(GxPrimitive::Triangles);
    list.vertex({});
    list.vertex({});
    CHECK_PANICS(list.finish({})); // two vertices of a triangle
    list.clear();
    list.begin(GxPrimitive::Quads);
    for (int i = 0; i < 3; i++)
        list.vertex({});
    CHECK_PANICS(list.begin(GxPrimitive::Triangles));
    list.clear();
    CHECK_PANICS(list.vertex({fx12(9), fx12(0), fx12(0)})); // (outside Begin, and) past 8
    list.begin(GxPrimitive::Triangles);
    CHECK_PANICS(list.vertex({fx12(9), fx12(0), fx12(0)}));
    list.clear();
    list.finish({});
    CHECK_PANICS(list.matrixIdentity()); // after SWAP_BUFFERS
    CHECK_PANICS(list.add(GxCommand::Nop));
}

TEST(geometry_list_panics_when_full)
{
    uint32_t words[4];
    GeometryList list(words, 4);
    list.matrixMode(GxMatrixMode::Position); // 2 words
    list.color(0);                           // 1
    list.color(0);                           // 1
    CHECK(list.wordCount() == 4);
    CHECK_PANICS(list.color(0));
}

// --- Calls: blocks sent from where they are ---------------------------------------------------

namespace {
// A closed block: one group, Color and its parameter.
const uint32_t RED_BLOCK[2] = {uint32_t(GxCommand::Color), 0x001F};
} // namespace

TEST(geometry_list_calls_split_the_list_into_segments)
{
    uint32_t words[64];
    GeometryCall calls[4];
    GeometryList list(words, 64, calls, 4);
    list.matrixIdentity();                  // a group ending without parameters: its dummy before the call
    list.callPacked(RED_BLOCK, 2, 1, 3);    // (counts as the block says)
    list.color(0x7FFF);
    list.callPacked(RED_BLOCK, 2, 1, 3);
    list.finish({});
    CHECK(list.segmentCount() == 5 && list.callCount() == 2);
    GeometrySegment s = list.segment(0);
    CHECK(s.words == words && s.wordCount == 2 && words[1] == 0); // MatrixIdentity, its dummy
    s = list.segment(1);
    CHECK(s.words == RED_BLOCK && s.wordCount == 2);
    s = list.segment(2);
    CHECK(s.words == words + 2 && s.wordCount == 2); // Color, white
    CHECK(list.segment(3).words == RED_BLOCK);
    s = list.segment(4);
    CHECK(s.words == words + 4 && s.wordCount == 2 && (words[4] & 0xFF) == uint32_t(GxCommand::SwapBuffers));
    // Counters: the list's own words, and what is sent.
    CHECK(list.wordCount() == 6 && list.wordsSent() == 10);
    CHECK(list.polygons() == 2 && list.vertices() == 6);
    CHECK_PANICS(list.segment(5));
    list.clear();
    CHECK(list.callCount() == 0 && list.segmentCount() == 1 && list.wordsSent() == 0);
}

TEST(geometry_list_call_at_the_start_leaves_an_empty_segment)
{
    uint32_t words[16];
    GeometryCall calls[2];
    GeometryList list(words, 16, calls, 2);
    list.callPacked(RED_BLOCK, 2, 0, 0);
    list.finish({});
    CHECK(list.segment(0).wordCount == 0); // the DS skips it (a DMA of 0 words would send 2^21)
    CHECK(list.segment(1).wordCount == 2 && list.segment(2).wordCount == 2);
}

TEST(geometry_list_call_table_full_panics)
{
    uint32_t words[16];
    GeometryCall calls[1];
    GeometryList list(words, 16, calls, 1);
    list.callPacked(RED_BLOCK, 2, 0, 0);
    CHECK_PANICS(list.callPacked(RED_BLOCK, 2, 0, 0));
    GeometryList noTable(words, 16); // copies only
    CHECK_PANICS(noTable.callPacked(RED_BLOCK, 2, 0, 0));
    noTable.begin(GxPrimitive::Triangles);
    CHECK_PANICS(noTable.appendPacked(RED_BLOCK, 2, 0, 0)); // inside Begin .. End
}

TEST(vram_home_finds_3d_memory_in_its_banks)
{
    // R1: texture slot 0 is bank A; palettes in G (16 KB).
    const VramRecipe r1 = VramRecipe::threeD();
    VramHome h = vramHome(r1, BankUse::Textures, 100);
    CHECK(h.bank == 0 && h.byteOffset == 100 && h.bytesLeft == 128 * KB - 100);
    CHECK(vramHome(r1, BankUse::Textures, 128 * KB).bank == -1); // slot 1: unmapped
    h = vramHome(r1, BankUse::TexturePalettes, 16);
    CHECK(h.bank == 6 && h.byteOffset == 16 && h.bytesLeft == 16 * KB - 16);
    CHECK(vramHome(r1, BankUse::TexturePalettes, 16 * KB).bank == -1);
    // R3: four slots, A..D in order; palettes in E (64 KB).
    const VramRecipe r3 = VramRecipe::allVram3D();
    h = vramHome(r3, BankUse::Textures, 3 * 128 * KB + 8);
    CHECK(h.bank == 3 && h.byteOffset == 8);
    CHECK(vramHome(r3, BankUse::TexturePalettes, 60 * KB).bank == 4);
    CHECK(vramHome(VramRecipe::twoD(), BankUse::Textures, 0).bank == -1);
}

TEST(geometry_list_draws_either_half_of_its_screen_view)
{
    uint32_t words[64];
    GeometryList list(words, 64);
    GxMatrix4x4 projection;
    for (int i = 0; i < GxMatrix4x4::WORD_COUNT; i++)
        projection.words[i] = 100 * i + 7; // words 4i + 0 feed clip x, 4i + 3 clip w
    list.screenView(projection);
    list.matrixMode(GxMatrixMode::PositionVector);
    list.finish(GxSwap{});
    auto viewportWord = [&] {
        for (int i = 0; i < list.wordCount(); i++)
            if (words[i] == gxViewport(0, 0, 127, 191) || words[i] == gxViewport(128, 0, 255, 191) ||
                words[i] == gxViewport(0, 0, 255, 191))
                return words[i];
        return 0u;
    };
    int matrixStart = -1; // word 1 (107) is never rewritten
    for (int i = 1; i < list.wordCount() && matrixStart < 0; i++)
        if (words[i] == 107)
            matrixStart = i - 1;
    auto matrixWord = [&](int i) { return int32_t(words[matrixStart + i]); };
    CHECK(viewportWord() == gxViewport(0, 0, 255, 191) && matrixWord(4) == 407);
    list.drawHalf(ScreenHalf::Left);
    CHECK(viewportWord() == gxViewport(0, 0, 127, 191));
    CHECK(matrixWord(4) == 2 * 407 + 707 && matrixWord(0) == 2 * 7 + 307 && matrixWord(5) == 507);
    list.drawHalf(ScreenHalf::Right);
    CHECK(viewportWord() == gxViewport(128, 0, 255, 191));
    CHECK(matrixWord(4) == 2 * 407 - 707 && matrixWord(15) == 1507);
    list.drawHalf(ScreenHalf::Whole);
    CHECK(viewportWord() == gxViewport(0, 0, 255, 191) && matrixWord(4) == 407);
}

TEST(geometry_list_narrows_a_second_view_projection_too)
{
    // A sky's projection (Sky3D) loaded after the screen's: drawHalf must narrow both, or the sky
    // would be drawn whole into each half.
    uint32_t words[80];
    GeometryList list(words, 80);
    GxMatrix4x4 screen, sky;
    for (int i = 0; i < GxMatrix4x4::WORD_COUNT; i++)
    {
        screen.words[i] = 100 * i + 7;
        sky.words[i] = 100 * i + 9;
    }
    list.screenView(screen);
    list.matrixPush();
    list.viewProjection(sky);
    list.matrixPop();
    list.finish(GxSwap{});
    int skyStart = -1; // word 1 (109) is never rewritten
    for (int i = 1; i < list.wordCount() && skyStart < 0; i++)
        if (words[i] == 109)
            skyStart = i - 1;
    CHECK(skyStart > 0 && int32_t(words[skyStart + 4]) == 409);
    list.drawHalf(ScreenHalf::Right);
    CHECK(int32_t(words[skyStart + 4]) == 2 * 409 - 709 && int32_t(words[skyStart + 5]) == 509);
    list.drawHalf(ScreenHalf::Whole);
    CHECK(int32_t(words[skyStart + 4]) == 409);
}

namespace {

// Some frames of a game against the geometry engine, in ticks of a 1000-tick frame: the CPU's work, then the
// list, which waits for the last swap. Returns how many of the last 20 pictures were a frame late.
int latePictures(int cpu, int engine, bool recover, int &leftOut)
{
    constexpr int FRAME = 1000, FRAMES = 60;
    LateSwap late;
    int swapAt = 0; // the VBlank at which the last list's swap happens, and the engine is free
    int count = 0, engineTicks = 0;
    leftOut = 0;
    for (int f = 0; f < FRAMES; f++)
    {
        const int start = f * FRAME, work = f == 0 ? FRAME - 10 : cpu; // the first frame is slow
        const int present = start + work;
        if (recover && late.leaveOut(swapAt > present, uint32_t(engineTicks), uint32_t(FRAME - work), 60))
        {
            leftOut++;
            continue;
        }
        const int begins = swapAt > present ? swapAt : present, ends = begins + engine;
        engineTicks = engine;
        swapAt = (ends / FRAME + 1) * FRAME;
        if (f >= FRAMES - 20 && swapAt > start + FRAME)
            count++;
    }
    return count;
}

} // namespace

TEST(late_swap_leaves_out_one_list_and_the_rest_are_on_time)
{
    int leftOut = 0;
    CHECK(latePictures(300, 90, false, leftOut) == 20); // without it, a slow first frame makes every one late
    CHECK(latePictures(300, 90, true, leftOut) == 0 && leftOut == 1);
    // Frame and list together longer than a frame: the overlap stays, and every frame has its picture.
    CHECK(latePictures(800, 300, true, leftOut) == 20 && leftOut == 0);
    // Too near the limit to be sure.
    CHECK(latePictures(870, 90, true, leftOut) == 20 && leftOut == 0);
}
