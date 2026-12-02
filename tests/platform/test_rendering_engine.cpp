// Tests for RenderingEngine (platform/pc/rendering_engine.h): polygon lists made by hand (screen
// vertices, as the geometry engine leaves them) drawn into the 3D picture, one rule per test:
// clearing, coverage, depth, interpolation, translucency and order, wireframe, textures. Then
// the whole path through DisplayEmulator, and the cube against a melonDS screenshot.

#include "duality/core/color.h"
#include "duality/core/math/projection.h"
#include "duality/core/math/transform3d.h"
#include "duality/platform/geometry_list.h"
#include "duality/platform/pc/display_emulator.h"
#include "duality/platform/pc/rendering_engine.h"
#include "duality/render/texel_format.h"
#include "tests/check.h"
#include "third_party/lodepng/lodepng.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace {

constexpr int W = RenderingEngine::WIDTH, H = RenderingEngine::HEIGHT;
constexpr int32_t ONE = 4096;

struct Corner
{
    int x, y;
    uint32_t depth = 0x100000;
    int32_t w = ONE;
    uint8_t r = 63, g = 63, b = 63;
    int16_t s = 0, t = 0;
};

// Adds a polygon with these corners and POLYGON_ATTR to a list.
void add(PolygonList &list, std::initializer_list<Corner> corners, GxPolygonAttributes a = {}, uint32_t image = 0,
         uint32_t paletteBase = 0)
{
    GxScreenPolygon &p = list.polygons[list.polygonCount++];
    p.attributes = gxPolygonAttributes(a);
    p.textureImage = image;
    p.paletteBase = paletteBase;
    for (const Corner &c : corners)
    {
        GxScreenVertex &v = list.vertices[list.vertexCount];
        v.x = c.x;
        v.y = c.y;
        v.depth = c.depth;
        v.w = c.w;
        v.r = c.r;
        v.g = c.g;
        v.b = c.b;
        v.s = c.s;
        v.t = c.t;
        p.vertices[p.vertexCount++] = uint16_t(list.vertexCount++);
    }
}

// A rectangle in one colour (6 bits per channel) at one depth.
void rectangle(PolygonList &list, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b,
               uint32_t depth = 0x100000, GxPolygonAttributes a = {})
{
    add(list,
        {{x0, y0, depth, ONE, r, g, b}, {x0, y1, depth, ONE, r, g, b}, {x1, y1, depth, ONE, r, g, b},
         {x1, y0, depth, ONE, r, g, b}},
        a);
}

struct Rendered
{
    std::vector<uint8_t> texels = std::vector<uint8_t>(512 * 1024);
    std::vector<uint16_t> palettes = std::vector<uint16_t>(48 * 1024);
    PolygonList *list = new PolygonList(); // large: on the heap
    RenderingEngine engine;
    ThreeDState settings;
    ~Rendered() { delete list; }
    const ThreeDPixel &draw(int x = 0, int y = 0)
    {
        engine.render(*list, settings, texels.data(), palettes.data());
        return engine.pixel(x, y);
    }
    int count(uint8_t r, uint8_t g, uint8_t b) const
    {
        int n = 0;
        for (int i = 0; i < W * H; i++)
        {
            const ThreeDPixel &p = engine.picture()[i];
            n += p.alpha > 0 && p.r == r && p.g == g && p.b == b;
        }
        return n;
    }
};

GxPolygonAttributes translucent(int alpha, int id = 0)
{
    GxPolygonAttributes a;
    a.alpha = uint8_t(alpha);
    a.id = uint8_t(id);
    return a;
}

} // namespace

// --- Clearing ------------------------------------------------------------------------------

TEST(rendering_engine_clears_to_transparent_far)
{
    Rendered r;
    const ThreeDPixel &p = r.draw(10, 10);
    CHECK(p.alpha == 0);
    CHECK(p.depth == 0xFFFFFF); // CLEAR_DEPTH 0x7FFF widened
}

TEST(rendering_engine_clear_colour_expands_to_6_bits)
{
    Rendered r;
    r.settings.clearColor = gxClearColor(rgb15(31, 0, 1), 31, 5, true);
    r.settings.clearDepth = 0x4000;
    const ThreeDPixel &p = r.draw(255, 191);
    CHECK(p.r == 63 && p.g == 0 && p.b == 3);
    CHECK(p.alpha == 31 && p.opaqueId == 5 && p.fog);
    CHECK(p.depth == 0x4000u * 0x200);
}

// --- Coverage ------------------------------------------------------------------------------

TEST(rendering_engine_whole_screen_quad_covers_every_pixel_once)
{
    Rendered r;
    rectangle(*r.list, 0, 0, 256, 192, 63, 0, 0);
    r.draw();
    CHECK(r.count(63, 0, 0) == W * H);
}

TEST(rendering_engine_rectangle_covers_its_pixels_exactly)
{
    Rendered r;
    rectangle(*r.list, 10, 20, 14, 23, 0, 63, 0);
    r.draw();
    CHECK(r.count(0, 63, 0) == 4 * 3);
    CHECK(r.engine.pixel(10, 20).alpha == 31);
    CHECK(r.engine.pixel(13, 22).alpha == 31);
    CHECK(r.engine.pixel(14, 22).alpha == 0); // right edge excluded
    CHECK(r.engine.pixel(13, 23).alpha == 0); // bottom edge excluded
    CHECK(r.engine.pixel(9, 20).alpha == 0 && r.engine.pixel(10, 19).alpha == 0);
}

TEST(rendering_engine_triangles_sharing_an_edge_neither_overlap_nor_leave_gaps)
{
    // Pixel centres strictly left of the diagonal x + y = 4 belong to the first: rows of 3, 2, 1, 0.
    Rendered r;
    add(*r.list, {{0, 0, 0x100000, ONE, 63, 0, 0}, {0, 4, 0x100000, ONE, 63, 0, 0}, {4, 0, 0x100000, ONE, 63, 0, 0}});
    add(*r.list, {{4, 0, 0x100000, ONE, 0, 0, 63}, {0, 4, 0x100000, ONE, 0, 0, 63}, {4, 4, 0x100000, ONE, 0, 0, 63}});
    r.draw();
    CHECK(r.count(63, 0, 0) == 6);
    CHECK(r.count(0, 0, 63) == 10);
    CHECK(r.engine.pixel(2, 0).r == 63 && r.engine.pixel(3, 0).b == 63);
}

TEST(rendering_engine_counts_the_busiest_line)
{
    Rendered r;
    rectangle(*r.list, 0, 0, 8, 8, 63, 0, 0);
    rectangle(*r.list, 0, 4, 8, 12, 63, 0, 0);
    rectangle(*r.list, 0, 6, 8, 7, 63, 0, 0);
    r.draw();
    CHECK(r.engine.busiestLinePolygons() == 3); // line 6
}

// --- Depth ---------------------------------------------------------------------------------

TEST(rendering_engine_nearer_polygon_wins_in_either_order)
{
    for (bool nearFirst : {true, false})
    {
        Rendered r;
        if (nearFirst)
            rectangle(*r.list, 0, 0, 8, 8, 63, 0, 0, 0x100000);
        rectangle(*r.list, 0, 0, 8, 8, 0, 63, 0, 0x200000);
        if (!nearFirst)
            rectangle(*r.list, 0, 0, 8, 8, 63, 0, 0, 0x100000);
        CHECK(r.draw(4, 4).r == 63);
        CHECK(r.engine.pixel(4, 4).depth == 0x100000);
    }
}

TEST(rendering_engine_equal_depth_fails_less_passes_equal)
{
    Rendered r;
    rectangle(*r.list, 0, 0, 8, 8, 63, 0, 0);
    rectangle(*r.list, 0, 0, 8, 8, 0, 63, 0); // same depth, "less": not drawn
    GxPolygonAttributes equal;
    equal.depthEqual = true;
    rectangle(*r.list, 0, 0, 4, 8, 0, 0, 63, 0x100000 + 0x100, equal); // within 0x200: drawn
    r.draw();
    CHECK(r.engine.pixel(6, 4).r == 63);
    CHECK(r.engine.pixel(2, 4).b == 63);
}

TEST(rendering_engine_w_buffer_compares_w)
{
    Rendered r;
    r.list->swap.wBuffer = true;
    // Same z, different w: the smaller w is nearer.
    add(*r.list, {{0, 0, 0x100000, 3 * ONE, 63, 0, 0}, {0, 8, 0x100000, 3 * ONE, 63, 0, 0}, {8, 8, 0x100000, 3 * ONE, 63, 0, 0}, {8, 0, 0x100000, 3 * ONE, 63, 0, 0}});
    add(*r.list, {{0, 0, 0x100000, 2 * ONE, 0, 63, 0}, {0, 8, 0x100000, 2 * ONE, 0, 63, 0}, {8, 8, 0x100000, 2 * ONE, 0, 63, 0}, {8, 0, 0x100000, 2 * ONE, 0, 63, 0}});
    CHECK(r.draw(4, 4).g == 63);
    CHECK(r.engine.pixel(4, 4).depth == uint32_t(2 * ONE));
}

// --- Interpolation -------------------------------------------------------------------------

TEST(rendering_engine_colour_runs_linearly_at_equal_w)
{
    Rendered r;
    add(*r.list, {{0, 0, 0x100000, ONE, 0, 0, 0}, {0, 1, 0x100000, ONE, 0, 0, 0}, {64, 1, 0x100000, ONE, 63, 0, 0}, {64, 0, 0x100000, ONE, 63, 0, 0}});
    r.draw();
    for (int x = 0; x < 64; x++) // the centre x + 1/2 of 64: 63 (x + 1/2) / 64, rounded down
        CHECK(r.engine.pixel(x, 0).r == (63 * (2 * x + 1)) / 128);
}

TEST(rendering_engine_texture_coordinates_are_perspective_correct)
{
    // Left edge w = 1, right edge w = 4: at the screen's middle the weight of the right is
    // (1/2 * 1) / (1/2 * 4 + 1/2 * 1) = 1/5, so s is a fifth of the way, not half.
    Rendered r;
    r.settings.control = gx_control::TEXTURES;
    GxTextureImage image;
    image.format = uint8_t(TexelFormat::Palette256);
    image.width = 256;
    for (int i = 0; i < 256; i++) // texel u has colour u % 32 in red
        r.texels[size_t(i)] = uint8_t(i);
    for (int i = 0; i < 256; i++)
        r.palettes[size_t(i)] = rgb15(i % 32, 0, 0);
    add(*r.list,
        {{0, 0, 0x100000, ONE, 63, 63, 63, 0, 0}, {0, 2, 0x100000, ONE, 63, 63, 63, 0, 0},
         {200, 2, 0x100000, 4 * ONE, 63, 63, 63, 100 * 16, 0}, {200, 0, 0x100000, 4 * ONE, 63, 63, 63, 100 * 16, 0}},
        {}, gxTextureImage(image));
    r.draw();
    // Pixel 99's centre is 99.5 / 200 across: weight 99.5 / (100.5 * 4 + 99.5) = 0.1984 -> texel 19.
    const int red = r.engine.pixel(99, 0).r;
    CHECK(red == 2 * 19 + 1);
}

// --- Translucency and order ----------------------------------------------------------------

TEST(rendering_engine_translucent_blends_over_opaque)
{
    Rendered r;
    rectangle(*r.list, 0, 0, 8, 8, 63, 0, 0, 0x200000);
    rectangle(*r.list, 0, 0, 8, 8, 0, 0, 63, 0x100000, translucent(15));
    const ThreeDPixel &p = r.draw(4, 4);
    // (new * 16 + old * 16) / 32
    CHECK(p.r == 31 && p.b == 31 && p.alpha == 31);
    CHECK(p.depth == 0x200000); // translucent pixels keep the old depth unless asked
}

TEST(rendering_engine_translucent_drawn_after_opaque_whatever_the_list_order)
{
    Rendered r;
    rectangle(*r.list, 0, 0, 8, 8, 0, 0, 63, 0x100000, translucent(15)); // first in the list, nearer
    rectangle(*r.list, 0, 0, 8, 8, 63, 0, 0, 0x200000);
    const ThreeDPixel &p = r.draw(4, 4);
    CHECK(p.r == 31 && p.b == 31);
}

TEST(rendering_engine_translucent_over_nothing_keeps_its_alpha)
{
    Rendered r;
    rectangle(*r.list, 0, 0, 8, 8, 0, 0, 63, 0x100000, translucent(10));
    const ThreeDPixel &p = r.draw(4, 4);
    CHECK(p.b == 63 && p.alpha == 10);
}

TEST(rendering_engine_one_translucent_id_covers_a_pixel_once)
{
    Rendered same, different;
    for (Rendered *r : {&same, &different})
    {
        rectangle(*r->list, 0, 0, 8, 8, 63, 0, 0, 0x300000);
        rectangle(*r->list, 0, 0, 8, 8, 0, 0, 63, 0x200000, translucent(15, 1));
        rectangle(*r->list, 0, 0, 8, 8, 0, 0, 63, 0x100000, translucent(15, r == &same ? 1 : 2));
    }
    CHECK(same.draw(4, 4).b == 31);      // the second is refused
    CHECK(different.draw(4, 4).b == 47); // (63 * 16 + 31 * 16) / 32
}

TEST(rendering_engine_translucent_writes_depth_when_asked)
{
    Rendered r;
    GxPolygonAttributes a = translucent(15);
    a.translucentDepth = true;
    rectangle(*r.list, 0, 0, 8, 8, 0, 0, 63, 0x100000, a);
    CHECK(r.draw(4, 4).depth == 0x100000);
}

TEST(rendering_engine_alpha_test_drops_pixels_at_or_below_the_reference)
{
    Rendered r;
    r.settings.control = gx_control::ALPHA_TEST | gx_control::ALPHA_BLENDING;
    r.settings.alphaTestReference = 10;
    rectangle(*r.list, 0, 0, 4, 8, 0, 0, 63, 0x100000, translucent(10));
    rectangle(*r.list, 4, 0, 8, 8, 0, 0, 63, 0x100000, translucent(11));
    r.draw();
    CHECK(r.engine.pixel(2, 4).alpha == 0);
    CHECK(r.engine.pixel(6, 4).alpha == 11);
}

// --- Fog (3D-9) ----------------------------------------------------------------------------

namespace {
// Fog from depth 0x2000 to 0x2000 + 32 x 0x40 (shift 4: step 0x40), densities 0, 4, 8, .. 124,
// then 127 (full) in the last entry; a white fog colour, opaque.
void setRampFog(ThreeDState &s)
{
    s.control = uint16_t(gx_control::DEFAULT | gx_control::FOG | 4 << 8);
    s.fogColor = rgb15(31, 31, 31) | 31u << 16;
    s.fogOffset = 0x2000 - 0x40;
    for (int i = 0; i < 32; i++)
        s.fogTable[i] = uint8_t(i == 31 ? 127 : i * 4);
}
GxPolygonAttributes fogged()
{
    GxPolygonAttributes a;
    a.fog = true;
    return a;
}
} // namespace

TEST(rendering_engine_fog_by_depth_table)
{
    Rendered r;
    setRampFog(r.settings);
    // Black rectangles at depths (15-bit) before the first boundary, halfway (between entries 15
    // and 16) and past the last; one more not fogged.
    rectangle(*r.list, 0, 0, 8, 8, 0, 0, 0, 0x1000u << 9, fogged());
    rectangle(*r.list, 8, 0, 16, 8, 0, 0, 0, (0x2000u + 15 * 0x40 + 0x20) << 9, fogged());
    rectangle(*r.list, 16, 0, 24, 8, 0, 0, 0, 0x7000u << 9, fogged());
    rectangle(*r.list, 24, 0, 32, 8, 0, 0, 0, 0x7000u << 9);
    r.draw();
    CHECK(r.engine.pixel(4, 4).r == 0);  // density[0] = 0
    CHECK(r.engine.pixel(12, 4).r == (63 * 62) >> 7); // halfway between 60 and 64
    CHECK(r.engine.pixel(20, 4).r == 63);  // 127 counts as 128: all fog
    CHECK(r.engine.pixel(28, 4).r == 0);   // its polygon isn't fogged
}

TEST(rendering_engine_fog_alpha_only_keeps_colour)
{
    Rendered r;
    setRampFog(r.settings);
    r.settings.control |= gx_control::FOG_ALPHA_ONLY;
    r.settings.fogColor = rgb15(31, 31, 31); // alpha 0: fades the picture's alpha out
    rectangle(*r.list, 0, 0, 8, 8, 0, 0, 0, 0x7000u << 9, fogged());
    r.draw();
    CHECK(r.engine.pixel(4, 4).r == 0 && r.engine.pixel(4, 4).alpha == 0);
}

TEST(rendering_engine_wireframe_draws_only_the_edges)
{
    Rendered r;
    rectangle(*r.list, 10, 10, 20, 20, 63, 63, 0, 0x100000, translucent(0));
    r.draw();
    CHECK(r.engine.pixel(15, 15).alpha == 0);
    CHECK(r.engine.pixel(10, 15).alpha == 31 && r.engine.pixel(15, 10).alpha == 31);
    CHECK(r.engine.pixel(20, 15).alpha == 31 && r.engine.pixel(15, 20).alpha == 31);
}

TEST(rendering_engine_shadow_polygons_wait_for_3d_10)
{
    Rendered r;
    GxPolygonAttributes a;
    a.mode = GxPolygonMode::Shadow;
    rectangle(*r.list, 0, 0, 8, 8, 63, 0, 0, 0x100000, a);
    CHECK(r.draw(4, 4).alpha == 0);
}

// --- Textures ------------------------------------------------------------------------------

TEST(rendering_engine_modulation_and_decal)
{
    Rendered r;
    r.settings.control = gx_control::TEXTURES;
    r.palettes[1] = rgb15(31, 15, 0);
    r.palettes[2] = rgb15(0, 0, 31);
    for (int i = 0; i < 64; i++)
        r.texels[size_t(i)] = 1;
    r.texels[size_t(64)] = uint8_t(2 | 3 << 5); // a second texture: A3I5, colour 2 at alpha 3 (-> 13)
    GxTextureImage image;
    image.format = uint8_t(TexelFormat::Palette256);
    GxTextureImage glass = image;
    glass.format = uint8_t(TexelFormat::A3I5);
    glass.offset = 64;
    // Modulation with a white vertex: the texel's colour, 6-bit: 31 -> 63, 15 -> 31, 0 -> 0.
    add(*r.list, {{0, 0}, {0, 8}, {8, 8}, {8, 0}}, {}, gxTextureImage(image));
    // Modulation with a grey vertex (31): ((63 + 1) * 32 - 1) / 64 = 31.
    add(*r.list, {{8, 0, 0x100000, ONE, 31, 31, 31}, {8, 8, 0x100000, ONE, 31, 31, 31}, {16, 8, 0x100000, ONE, 31, 31, 31}, {16, 0, 0x100000, ONE, 31, 31, 31}}, {}, gxTextureImage(image));
    // Decal with A3I5 alpha 13 over a red vertex: (63 * 13 + 0 * 18) / 32 blue, (0 * 13 + 63 * 18) / 32 red.
    GxPolygonAttributes decal;
    decal.mode = GxPolygonMode::Decal;
    add(*r.list, {{16, 0, 0x100000, ONE, 63, 0, 0}, {16, 8, 0x100000, ONE, 63, 0, 0}, {24, 8, 0x100000, ONE, 63, 0, 0}, {24, 0, 0x100000, ONE, 63, 0, 0}}, decal, gxTextureImage(glass));
    r.draw();
    const ThreeDPixel &white = r.engine.pixel(4, 4), &grey = r.engine.pixel(12, 4), &d = r.engine.pixel(20, 4);
    CHECK(white.r == 63 && white.g == 31 && white.b == 0);
    CHECK(grey.r == 31);
    CHECK(d.b == (63 * 13) / 32 && d.r == (63 * 18) / 32 && d.alpha == 31);
}

TEST(rendering_engine_transparent_texels_leave_holes)
{
    Rendered r;
    r.settings.control = gx_control::TEXTURES;
    r.palettes[1] = rgb15(31, 31, 31);
    r.texels[0] = 0x01; // texel 0 colour 1, the rest colour 0 (transparent)
    GxTextureImage image;
    image.format = uint8_t(TexelFormat::Palette256);
    image.colour0Transparent = true;
    image.repeatS = image.repeatT = false;
    add(*r.list, {{0, 0, 0x100000, ONE, 63, 63, 63, 0, 0}, {0, 8, 0x100000, ONE, 63, 63, 63, 0, 128}, {8, 8, 0x100000, ONE, 63, 63, 63, 128, 128}, {8, 0, 0x100000, ONE, 63, 63, 63, 128, 0}}, {}, gxTextureImage(image));
    r.draw();
    CHECK(r.engine.pixel(0, 0).alpha == 31);
    CHECK(r.engine.pixel(5, 5).alpha == 0);
}

TEST(rendering_engine_textures_off_in_disp3dcnt_draw_the_vertex_colour)
{
    Rendered r;
    r.settings.control = 0;
    GxTextureImage image;
    image.format = uint8_t(TexelFormat::Palette256);
    add(*r.list, {{0, 0, 0x100000, ONE, 10, 20, 30}, {0, 8, 0x100000, ONE, 10, 20, 30}, {8, 8, 0x100000, ONE, 10, 20, 30}, {8, 0, 0x100000, ONE, 10, 20, 30}}, {}, gxTextureImage(image));
    const ThreeDPixel &p = r.draw(4, 4);
    CHECK(p.r == 10 && p.g == 20 && p.b == 30);
}

// --- Through the display emulator ------------------------------------------------------------

namespace {

constexpr uint16_t GREY = rgb15(8, 8, 8);

// A display with the 3D recipe and BG0 showing 3D, a grey backdrop.
DisplayEmulator *threeDDisplay()
{
    DisplayEmulator *d = new DisplayEmulator();
    d->setRecipe(VramRecipe::threeD());
    ScreenPlan plan = ScreenPlan::standard();
    plan.roles[0] = LayerRole::ThreeD;
    plan.roles[2] = plan.roles[3] = LayerRole::Off;
    d->setPlan(Engine::Main, plan);
    d->setBackdrop(Engine::Main, GREY);
    return d;
}

struct RenderedScreens
{
    std::vector<uint32_t> top = std::vector<uint32_t>(W * H), bottom = std::vector<uint32_t>(W * H);
};

// The cube of examples/cube, as scenes/cube_still.scene.json holds it: turned startTurnX = 2731
// (30 degrees) about x and startTurnY = 4096 (45 degrees) about y, textured, front faces only.
// The same commands as RawCube::draw(), the checker at the start of texture and palette memory.
void cubeList(GeometryList &gx, DisplayEmulator &d)
{
    static const uint8_t CHECKER_TEXELS[16] = {0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA,
                                               0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55};
    static const uint16_t CHECKER_COLOURS[4] = {0, rgb15(31, 31, 31), rgb15(18, 18, 20), 0};
    d.writeTextureMemory(0, CHECKER_TEXELS, 16);
    d.writeTexturePalette(0, CHECKER_COLOURS, 4);
    struct Face
    {
        uint16_t colour;
        int8_t corners[4][3];
    };
    static const Face FACES[6] = {
        {rgb15(31, 8, 8), {{-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}}},
        {rgb15(8, 31, 8), {{1, -1, -1}, {-1, -1, -1}, {-1, 1, -1}, {1, 1, -1}}},
        {rgb15(8, 8, 31), {{1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {1, 1, 1}}},
        {rgb15(31, 31, 8), {{-1, -1, -1}, {-1, -1, 1}, {-1, 1, 1}, {-1, 1, -1}}},
        {rgb15(8, 31, 31), {{-1, 1, 1}, {1, 1, 1}, {1, 1, -1}, {-1, 1, -1}}},
        {rgb15(31, 8, 31), {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}}},
    };
    static const int TEXELS[4][2] = {{0, 0}, {16, 0}, {16, 16}, {0, 16}};
    gx.viewport(0, 0, 255, 191);
    gx.matrixMode(GxMatrixMode::Projection);
    gx.matrixLoad(Projection::createPerspective(6372, fx12(4) / 3, 0.25_fx, 32_fx).toGx());
    gx.matrixMode(GxMatrixMode::PositionVector);
    Transform3D model;
    model.basis = Basis::fromEuler(EulerAngles{2731, 4096, 0});
    model.origin = Vector3{0, 0, -4};
    gx.matrixLoad(model.toGx());
    gx.polygonAttributes(GxPolygonAttributes{});
    GxTextureImage image;
    image.format = uint8_t(TexelFormat::Palette4);
    gx.textureImage(gxTextureImage(image));
    gx.paletteBase(gxPaletteBase(0, uint8_t(TexelFormat::Palette4)));
    gx.begin(GxPrimitive::Quads);
    for (const Face &face : FACES)
    {
        gx.color(face.colour);
        for (int i = 0; i < 4; i++)
        {
            gx.texCoord(TEXELS[i][0] * 16, TEXELS[i][1] * 16);
            gx.vertex(Vector3{face.corners[i][0], face.corners[i][1], face.corners[i][2]});
        }
    }
    gx.end();
    gx.finish(GxSwap{});
}

} // namespace

TEST(display_emulator_shows_3d_as_bg0_over_the_backdrop)
{
    DisplayEmulator *d = threeDDisplay();
    std::vector<uint32_t> words(256);
    GeometryList gx(words.data(), int(words.size()));
    // A quad over the left half of the screen, in clip space directly (identity matrices).
    gx.polygonAttributes(GxPolygonAttributes{});
    gx.textureImage(0);
    gx.color(rgb15(31, 0, 0));
    gx.begin(GxPrimitive::Quads);
    gx.vertex(Vector3{-1, -1, 0});
    gx.vertex(Vector3{0, -1, 0});
    gx.vertex(Vector3{0, 1, 0});
    gx.vertex(Vector3{-1, 1, 0});
    gx.end();
    gx.finish(GxSwap{});
    ThreeDState threeD;
    threeD.geometry = &gx;
    d->runGeometry(threeD);
    DisplayState state;
    RenderedScreens s;
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(s.top[size_t(100 * W + 10)] == DisplayEmulator::toArgb(rgb15(31, 0, 0)));
    CHECK(s.top[size_t(100 * W + 200)] == DisplayEmulator::toArgb(GREY)); // the clear colour is transparent
    delete d;
}

TEST(display_emulator_without_the_3d_role_shows_no_3d)
{
    DisplayEmulator *d = new DisplayEmulator();
    d->setBackdrop(Engine::Main, GREY);
    std::vector<uint32_t> words(256);
    GeometryList gx(words.data(), int(words.size()));
    gx.color(rgb15(31, 0, 0));
    gx.begin(GxPrimitive::Quads);
    for (Vector3 v : {Vector3{-1, -1, 0}, Vector3{1, -1, 0}, Vector3{1, 1, 0}, Vector3{-1, 1, 0}})
        gx.vertex(v);
    gx.end();
    gx.finish(GxSwap{});
    ThreeDState threeD;
    threeD.geometry = &gx;
    d->runGeometry(threeD);
    DisplayState state;
    RenderedScreens s;
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(s.top[size_t(100 * W + 100)] == DisplayEmulator::toArgb(GREY));
    delete d;
}

// The cube against melonDS (3D-6's "done when"): tests/data/3d/cube_still_melonds.png is a
// screenshot of `run cube_still` in melonDS, the top screen (256 x 192) or both (256 x 384), or
// either at a whole multiple of that size (the saved one was taken from melonDS 1.0 RC by
// sampling each DS pixel's centre in a capture of its window). Only the cube's pixels count
// (those either side draws; the background is black in both): 85 % of them must be within 3
// five-bit steps per channel. The rest differ along polygon edges (the DS's edge rules) and
// checker boundaries (interpolation rounding): docs/3d.html 5d, "Known differences". Measured
// 2026-11-30: 87.85 %, colours exact where pixels agree. Skipped, with a note, while the
// screenshot is missing. Writes build/tests/cube_still_pc.png either way, for a look by eye.
TEST(rendering_engine_cube_matches_melonds_within_tolerance)
{
    DisplayEmulator *d = threeDDisplay();
    d->setBackdrop(Engine::Main, 0);
    std::vector<uint32_t> words(1024);
    GeometryList gx(words.data(), int(words.size()));
    cubeList(gx, *d);
    ThreeDState threeD;
    threeD.geometry = &gx;
    d->runGeometry(threeD);
    DisplayState state;
    RenderedScreens s;
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(d->geometry().polygons().polygonCount == 3); // three faces face the camera

    std::vector<uint8_t> rgba(size_t(W * H * 4));
    for (int i = 0; i < W * H; i++)
    {
        rgba[size_t(i * 4)] = uint8_t(s.top[size_t(i)] >> 16);
        rgba[size_t(i * 4 + 1)] = uint8_t(s.top[size_t(i)] >> 8);
        rgba[size_t(i * 4 + 2)] = uint8_t(s.top[size_t(i)]);
        rgba[size_t(i * 4 + 3)] = 255;
    }
    lodepng::encode("build/tests/cube_still_pc.png", rgba, W, H);

    std::vector<uint8_t> reference;
    unsigned rw = 0, rh = 0;
    if (lodepng::decode(reference, rw, rh, "tests/data/3d/cube_still_melonds.png") != 0)
    {
        std::printf("  (skipped: tests/data/3d/cube_still_melonds.png missing; see docs/3d.html 5e)\n");
        delete d;
        return;
    }
    const unsigned scale = rw / W;
    CHECK(scale >= 1 && rw == W * scale && (rh == H * scale || rh == 2 * H * scale));
    int cube = 0, close = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            const size_t at = (size_t(y * scale) * rw + size_t(x * scale)) * 4;
            const uint32_t pc = s.top[size_t(y * W + x)];
            const int ds[3] = {reference[at] >> 3, reference[at + 1] >> 3, reference[at + 2] >> 3};
            const int ours[3] = {int((pc >> 19) & 31), int((pc >> 11) & 31), int((pc >> 3) & 31)};
            if (ds[0] + ds[1] + ds[2] <= 2 && ours[0] + ours[1] + ours[2] <= 2)
                continue; // background on both
            cube++;
            close += std::abs(ds[0] - ours[0]) <= 3 && std::abs(ds[1] - ours[1]) <= 3 && std::abs(ds[2] - ours[2]) <= 3;
        }
    std::printf("  cube vs melonDS: %.2f %% of the cube's %d pixels within tolerance\n", 100.0 * close / cube, cube);
    CHECK(cube > 0 && close * 100 >= cube * 85);
    delete d;
}
