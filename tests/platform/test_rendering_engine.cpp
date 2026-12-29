// Tests for RenderingEngine (platform/pc/ds_display/rendering_engine.h): polygon lists made by hand (screen
// vertices, as the geometry engine leaves them) drawn into the 3D picture, one rule per test:
// clearing, coverage, depth, interpolation, translucency and order, wireframe, the special passes
// (edge marking, antialiasing, shadow volumes, the rear plane bitmap), textures. Then the whole
// path through DisplayEmulator, and examples/features_3d's still scenes against melonDS screenshots.

#include "duality/core/color.h"
#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/platform/pc/ds_display/rendering_engine.h"
#include "duality/platform/three_d/texel_format.h"
#include "examples/features_3d/source/raw_cube_scene.h" // the still scenes' commands, shared with the DS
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

TEST(rendering_engine_fog_falling_densities_round_towards_zero)
{
    // Between entries 14 (68) and 15 (64), 0x21 of 0x40 in: 68 - 4 x 0x21 / 0x40 is 66 rounded towards
    // zero (the step's division is a shift for speed; rounding down would give 65, red 31).
    Rendered r;
    setRampFog(r.settings);
    for (int i = 0; i < 32; i++)
        r.settings.fogTable[i] = uint8_t(124 - i * 4);
    rectangle(*r.list, 0, 0, 8, 8, 0, 0, 0, (0x2000u + 14 * 0x40 + 0x21) << 9, fogged());
    r.draw();
    CHECK(r.engine.pixel(4, 4).r == (63 * 66) >> 7);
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

// --- The special passes (3D-10) -----------------------------------------------------------

namespace {

GxPolygonAttributes withId(int id)
{
    GxPolygonAttributes a;
    a.id = uint8_t(id);
    return a;
}

GxPolygonAttributes shadowPolygon(int id, int alpha = 16)
{
    GxPolygonAttributes a;
    a.mode = GxPolygonMode::Shadow;
    a.alpha = uint8_t(alpha);
    a.id = uint8_t(id);
    return a;
}

constexpr uint16_t YELLOW = rgb15(31, 31, 0);

} // namespace

TEST(rendering_engine_edge_marking_outlines_against_another_id)
{
    Rendered r;
    r.settings.control = gx_control::DEFAULT | gx_control::EDGE_MARKING;
    r.settings.edgeColors[1] = YELLOW;
    rectangle(*r.list, 10, 10, 20, 20, 0, 0, 63, 0x100000, withId(8)); // EDGE_COLOR 1; the rear plane is ID 0
    r.draw();
    auto yellow = [&](int x, int y) {
        const ThreeDPixel &p = r.engine.pixel(x, y);
        return p.r == 63 && p.g == 63 && p.b == 0;
    };
    CHECK(yellow(10, 15) && yellow(19, 15) && yellow(15, 10) && yellow(15, 19)); // its outer pixels
    CHECK(!yellow(11, 15) && r.engine.pixel(15, 15).b == 63);                     // inside: its own colour
    CHECK(r.engine.pixel(9, 15).alpha == 0);                                      // nothing drawn outside
}

TEST(rendering_engine_edge_marking_skips_the_same_id_and_the_further_side)
{
    Rendered r;
    r.settings.control = gx_control::DEFAULT | gx_control::EDGE_MARKING;
    r.settings.clearColor = gxClearColor(0, 0, 8); // the rear plane has the same ID as the left square
    r.settings.edgeColors[1] = YELLOW;
    r.settings.edgeColors[2] = rgb15(0, 31, 0);
    rectangle(*r.list, 10, 10, 20, 20, 0, 0, 63, 0x100000, withId(8));  // near
    rectangle(*r.list, 20, 10, 30, 20, 63, 0, 0, 0x200000, withId(16)); // further, touching on the right
    r.draw();
    CHECK(r.engine.pixel(10, 15).b == 63 && r.engine.pixel(10, 15).r == 0); // against the rear plane's ID 8: none
    CHECK(r.engine.pixel(19, 15).r == 63 && r.engine.pixel(19, 15).g == 63); // nearer than its neighbour: marked
    CHECK(r.engine.pixel(20, 15).r == 63 && r.engine.pixel(20, 15).g == 0);  // further than its neighbour: not
    CHECK(r.engine.pixel(29, 15).g == 63 && r.engine.pixel(29, 15).r == 0);  // against the rear plane: marked
}

TEST(rendering_engine_antialiasing_softens_a_slanted_edge)
{
    Rendered r;
    r.settings.control = gx_control::DEFAULT | gx_control::ANTIALIASING;
    // A right triangle: its slanted side runs from (10, 10) to (40, 40).
    add(*r.list, {{10, 10}, {10, 40}, {40, 40}});
    r.draw();
    CHECK(r.engine.pixel(12, 30).alpha == 31);                                       // inside
    const ThreeDPixel &edge = r.engine.pixel(25, 25);                                // the slant crosses it corner to corner
    CHECK(edge.alpha > 10 && edge.alpha < 22 && edge.coverage > 10 && edge.coverage < 22);
    CHECK(r.engine.pixel(26, 24).alpha == 0);                                        // outside
    Rendered plain;                                                                  // without: whole pixels only
    add(*plain.list, {{10, 10}, {10, 40}, {40, 40}});
    plain.draw();
    const int alpha = plain.engine.pixel(25, 25).alpha;
    CHECK(alpha == 0 || alpha == 31);
}

TEST(rendering_engine_antialiasing_fills_a_shared_edge_from_both_polygons)
{
    Rendered r;
    r.settings.control = gx_control::DEFAULT | gx_control::ANTIALIASING;
    // A square from two triangles meeting on its diagonal, red below it, blue above.
    add(*r.list, {{10, 10, 0x100000, ONE, 63, 0, 0}, {10, 40, 0x100000, ONE, 63, 0, 0}, {40, 40, 0x100000, ONE, 63, 0, 0}});
    add(*r.list, {{10, 10, 0x100000, ONE, 0, 0, 63}, {40, 40, 0x100000, ONE, 0, 0, 63}, {40, 10, 0x100000, ONE, 0, 0, 63}});
    r.draw();
    for (int i = 10; i < 40; i++) // no see-through seam along the diagonal: each pixel mixes the two
    {
        const ThreeDPixel &p = r.engine.pixel(i, i);
        CHECK(p.alpha == 31 && p.r > 15 && p.b > 15);
    }
}

TEST(rendering_engine_shadow_falls_where_the_mask_is_hidden)
{
    Rendered r;
    r.list->swap.manualSort = true;
    rectangle(*r.list, 0, 0, 64, 64, 63, 63, 63, 0x400000, withId(2));                       // the floor
    rectangle(*r.list, 20, 20, 40, 40, 0, 0, 0, 0x500000, shadowPolygon(0));                  // mask: behind it
    rectangle(*r.list, 40, 20, 50, 40, 0, 0, 0, 0x300000, shadowPolygon(0));                  // mask: in front
    rectangle(*r.list, 10, 10, 60, 60, 0, 0, 0, 0x300000, shadowPolygon(1));                  // the shadow
    r.draw();
    CHECK(r.engine.pixel(30, 30).r < 63 && r.engine.pixel(30, 30).alpha == 31); // marked: darkened
    CHECK(r.engine.pixel(45, 30).r == 63);                                       // the mask in front marks nothing
    CHECK(r.engine.pixel(15, 15).r == 63);                                       // outside the mask
}

TEST(rendering_engine_shadow_skips_its_own_polygon_id)
{
    Rendered r;
    r.list->swap.manualSort = true;
    rectangle(*r.list, 0, 0, 64, 64, 63, 63, 63, 0x400000, withId(1)); // the caster's ID
    rectangle(*r.list, 20, 20, 40, 40, 0, 0, 0, 0x500000, shadowPolygon(0));
    rectangle(*r.list, 10, 10, 60, 60, 0, 0, 0, 0x300000, shadowPolygon(1));
    r.draw();
    CHECK(r.engine.pixel(30, 30).r == 63);
}

TEST(rendering_engine_shadow_marks_last_for_one_shadow)
{
    Rendered r;
    r.list->swap.manualSort = true;
    rectangle(*r.list, 0, 0, 64, 64, 63, 63, 63, 0x400000, withId(2));
    rectangle(*r.list, 20, 20, 40, 40, 0, 0, 0, 0x500000, shadowPolygon(0));
    rectangle(*r.list, 10, 10, 60, 60, 0, 0, 0, 0x300000, shadowPolygon(1));
    rectangle(*r.list, 10, 10, 60, 60, 0, 0, 0, 0x300000, shadowPolygon(3)); // a second shadow: the marks are used up
    r.draw();
    Rendered once;
    once.list->swap.manualSort = true;
    rectangle(*once.list, 0, 0, 64, 64, 63, 63, 63, 0x400000, withId(2));
    rectangle(*once.list, 20, 20, 40, 40, 0, 0, 0, 0x500000, shadowPolygon(0));
    rectangle(*once.list, 10, 10, 60, 60, 0, 0, 0, 0x300000, shadowPolygon(1));
    once.draw();
    CHECK(r.engine.pixel(30, 30).r == once.engine.pixel(30, 30).r);
}

TEST(rendering_engine_rear_plane_bitmap_colour_alpha_depth_and_scroll)
{
    Rendered r;
    r.settings.control = gx_control::DEFAULT | gx_control::REAR_PLANE_BITMAP;
    r.settings.clearColor = gxClearColor(0, 31, 5); // only its ID counts
    r.settings.rearPlaneOffset = 4;                  // 4 to the left
    auto set = [&](int slot, int x, int y, uint16_t value) {
        const size_t at = size_t(slot * 128 * 1024 + (y * 256 + x) * 2);
        r.texels[at] = uint8_t(value);
        r.texels[at + 1] = uint8_t(value >> 8);
    };
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++)
        {
            set(2, x, y, x < 128 ? uint16_t(0x8000 | rgb15(31, 0, 0)) : uint16_t(0)); // opaque red, then transparent
            set(3, x, y, uint16_t(x < 64 ? 0x400 : 0x7FFF));                         // near (24 bits: 0x80000), then far
        }
    rectangle(*r.list, 50, 0, 70, 8, 0, 63, 0, 0x100000); // behind "near", in front of "far"
    r.draw();
    CHECK(r.engine.pixel(0, 0).r == 63 && r.engine.pixel(0, 0).alpha == 31 && r.engine.pixel(0, 0).opaqueId == 5);
    CHECK(r.engine.pixel(130, 0).alpha == 0);                       // bitmap x 134: transparent
    CHECK(r.engine.pixel(252, 0).alpha == 31);                      // bitmap x 0 again: it wraps
    CHECK(r.engine.pixel(55, 0).r == 63);                           // bitmap x 59 is near: the polygon is hidden
    CHECK(r.engine.pixel(65, 0).g == 63);                           // bitmap x 69 is far: drawn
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

// The still scenes of examples/features_3d (source/raw_cube.h, raw_cube_scene.h): the cube turned
// startTurnX = 2731 (30 degrees) about x and startTurnY = 4096 (45 degrees) about y, textured, with
// the scene's switch (scenes/cube_still, cube_edges, cube_smooth, cube_shadow, cube_rear). The
// checker lands at the start of texture and palette memory, as on the DS; the rear plane bitmap
// in slots 2 and 3. `registers` gets what RawCube::setRegisters sets.
enum class CubeScene
{
    Still,
    Edges,
    Smooth,
    Shadow,
    Rear,
};

void cubeList(GeometryList &gx, DisplayEmulator &d, CubeScene scene, ThreeDState &registers)
{
    static const uint8_t CHECKER_TEXELS[16] = {0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA,
                                               0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55};
    static const uint16_t CHECKER_COLOURS[4] = {0, rgb15(31, 31, 31), rgb15(18, 18, 20), 0};
    d.writeTextureMemory(0, CHECKER_TEXELS, 16);
    d.writeTexturePalette(0, CHECKER_COLOURS, 4);
    RawCubeLook look;
    look.angles = EulerAngles{2731, 4096, 0};
    GxTextureImage image;
    image.format = uint8_t(TexelFormat::Palette4);
    look.imageParameter = gxTextureImage(image);
    look.paletteParameter = gxPaletteBase(0, uint8_t(TexelFormat::Palette4));
    look.polygonId = scene == CubeScene::Edges ? 8 : 0;
    look.shadowVolume = scene == CubeScene::Shadow;
    registers.control = gx_control::DEFAULT;
    if (scene == CubeScene::Edges)
        registers.control |= gx_control::EDGE_MARKING;
    if (scene == CubeScene::Smooth)
        registers.control |= gx_control::ANTIALIASING;
    registers.edgeColors[1] = rgb15(31, 31, 0);
    if (scene == CubeScene::Rear)
    {
        registers.control |= gx_control::REAR_PLANE_BITMAP;
        registers.rearPlaneOffset = REAR_PLANE_SCROLL;
        std::vector<uint16_t> colours(256), depths(256);
        for (int y = 0; y < 256; y++)
        {
            for (int x = 0; x < 256; x++)
            {
                colours[size_t(x)] = rearPlaneColour(x, y);
                depths[size_t(x)] = rearPlaneDepth(x, y);
            }
            d.writeTextureMemory(2 * 128 * 1024 + y * 512, colours.data(), 512);
            d.writeTextureMemory(3 * 128 * 1024 + y * 512, depths.data(), 512);
        }
    }
    drawRawCube(gx, look);
    GxSwap swap;
    swap.manualSort = scene == CubeScene::Shadow;
    gx.finish(swap);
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

TEST(display_emulator_moves_each_line_of_the_3d_picture_by_bg0hofs)
{
    DisplayEmulator *d = threeDDisplay();
    std::vector<uint32_t> words(256);
    GeometryList gx(words.data(), int(words.size()));
    gx.polygonAttributes(GxPolygonAttributes{});
    gx.textureImage(0);
    gx.color(rgb15(31, 0, 0));
    gx.begin(GxPrimitive::Quads); // the left half red: x 0..127
    for (Vector3 v : {Vector3{-1, -1, 0}, Vector3{0, -1, 0}, Vector3{0, 1, 0}, Vector3{-1, 1, 0}})
        gx.vertex(v);
    gx.end();
    gx.finish(GxSwap{});
    ThreeDState threeD;
    threeD.geometry = &gx;
    d->runGeometry(threeD);
    static LineTable table; // (large: not on the stack)
    table = LineTable{};
    table.lines[100].threeDScrollX = 20;        // moved left: the red edge at x 108
    table.lines[120].threeDScrollX = 512 - 20;  // moved right: 20 pixels of nothing first, no wrap
    DisplayState state;
    state[Engine::Main].lines = &table;
    RenderedScreens s;
    d->render(state, s.top.data(), s.bottom.data());
    const uint32_t red = DisplayEmulator::toArgb(rgb15(31, 0, 0)), grey = DisplayEmulator::toArgb(GREY);
    CHECK(s.top[size_t(100 * W + 100)] == red && s.top[size_t(100 * W + 110)] == grey);
    CHECK(s.top[size_t(120 * W + 10)] == grey && s.top[size_t(120 * W + 30)] == red);
    CHECK(s.top[size_t(120 * W + 140)] == red && s.top[size_t(120 * W + 150)] == grey);
    CHECK(s.top[size_t(50 * W + 120)] == red); // a line without a scroll: as drawn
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

TEST(display_emulator_dual_3d_shows_each_engines_picture_on_its_screen)
{
    DisplayEmulator *d = new DisplayEmulator();
    d->setRecipe(VramRecipe::dual3D());
    ScreenPlan top;
    top.roles[0] = LayerRole::ThreeD;
    top.roles[1] = LayerRole::Off;
    top.roles[2] = top.roles[3] = LayerRole::Off;
    ScreenPlan bottom = top;
    bottom.roles[0] = LayerRole::Off;
    bottom.roles[2] = LayerRole::ThreeD;
    d->setPlan(Engine::Main, top);
    d->setPlan(Engine::Sub, bottom);
    d->setBackdrop(Engine::Main, GREY);
    d->setBackdrop(Engine::Sub, GREY);
    // A quad over one half of the screen, in clip space (identity matrices), with an alpha.
    auto half = [](GeometryList &gx, bool left, uint16_t colour, int alpha) {
        GxPolygonAttributes a;
        a.alpha = uint8_t(alpha);
        gx.polygonAttributes(a);
        gx.textureImage(0);
        gx.color(colour);
        gx.begin(GxPrimitive::Quads);
        const fx12 x0 = left ? fx12(-1) : fx12(0), x1 = left ? fx12(0) : fx12(1);
        for (Vector3 v : {Vector3{x0, -1, 0}, Vector3{x1, -1, 0}, Vector3{x1, 1, 0}, Vector3{x0, 1, 0}})
            gx.vertex(v);
        gx.end();
        gx.finish(GxSwap{});
    };
    std::vector<uint32_t> mainWords(256), subWords(256);
    GeometryList mainList(mainWords.data(), int(mainWords.size())), subList(subWords.data(), int(subWords.size()));
    half(mainList, true, rgb15(31, 0, 0), 31);
    half(subList, false, rgb15(0, 0, 31), 16); // translucent: captured opaque
    DisplayState state;
    RenderedScreens s;
    const uint32_t red = DisplayEmulator::toArgb(rgb15(31, 0, 0)), blue = DisplayEmulator::toArgb(rgb15(0, 0, 31));
    const uint32_t grey = DisplayEmulator::toArgb(GREY);
    const size_t left = size_t(100 * W + 10), right = size_t(100 * W + 200);

    ThreeDState threeD; // the main engine's frame: its picture live on BG0; the bottom has nothing yet
    threeD.geometry = &mainList;
    threeD.picture = Engine::Main;
    d->runGeometry(threeD);
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(s.top[left] == red && s.top[right] == grey);
    CHECK(s.bottom[left] == grey && s.bottom[right] == grey);

    // The sub engine's: the top keeps its picture (BG2); the bottom's lines are copied before the capture
    // reaches them, so it still shows the last picture (none).
    threeD.geometry = &subList;
    threeD.picture = Engine::Sub;
    d->runGeometry(threeD);
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(s.top[left] == red && s.top[right] == grey);
    CHECK(s.bottom[left] == grey && s.bottom[right] == grey);

    threeD.geometry = &mainList; // the main engine's again: now the bottom shows its picture
    threeD.picture = Engine::Main;
    d->runGeometry(threeD);
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(s.top[left] == red && s.bottom[right] == blue);
    delete d;
}

TEST(display_emulator_multipass_joins_two_halves_into_one_picture)
{
    DisplayEmulator *d = new DisplayEmulator();
    d->setRecipe(VramRecipe::multipass3D());
    ScreenPlan top;
    top.roles[0] = LayerRole::ThreeD;
    top.roles[1] = top.roles[2] = top.roles[3] = LayerRole::Off;
    d->setPlan(Engine::Main, top);
    d->setBackdrop(Engine::Main, GREY);
    // One quad over the whole view, drawn by halves: the list is the same, its view rewritten.
    std::vector<uint32_t> words(256);
    GeometryList gx(words.data(), int(words.size()));
    GxMatrix4x4 identity;
    identity.words[0] = identity.words[5] = identity.words[10] = identity.words[15] = 4096;
    gx.screenView(identity);
    gx.matrixMode(GxMatrixMode::PositionVector);
    gx.matrixIdentity();
    gx.polygonAttributes(GxPolygonAttributes{});
    gx.textureImage(0);
    gx.color(rgb15(31, 0, 0));
    gx.begin(GxPrimitive::Quads);
    for (Vector3 v : {Vector3{-1, -1, 0}, Vector3{1, -1, 0}, Vector3{1, 1, 0}, Vector3{-1, 1, 0}})
        gx.vertex(v);
    gx.end();
    gx.finish(GxSwap{});
    DisplayState state;
    RenderedScreens s;
    const uint32_t red = DisplayEmulator::toArgb(rgb15(31, 0, 0)), grey = DisplayEmulator::toArgb(GREY);
    const size_t left = size_t(100 * W + 10), seam = size_t(100 * W + 128), right = size_t(100 * W + 200);
    ThreeDState threeD;
    threeD.geometry = &gx;
    auto frame = [&](ScreenHalf half) {
        gx.drawHalf(half);
        threeD.half = half;
        d->runGeometry(threeD);
        d->render(state, s.top.data(), s.bottom.data());
    };
    frame(ScreenHalf::Left); // the first pair is being drawn: the shown bank is still empty
    CHECK(s.top[left] == grey && s.top[right] == grey);
    frame(ScreenHalf::Right);
    CHECK(s.top[left] == grey && s.top[right] == grey);
    frame(ScreenHalf::Left); // a new pair: the first one's whole picture shows, the seam no brighter
    CHECK(s.top[left] == red && s.top[seam] == red && s.top[right] == red);
    delete d;
}

namespace {

// The cube against melonDS (3D-6's "done when", and 3D-10's per pass): tests/data/3d/NAME_melonds.png
// is a screenshot of `run NAME` in melonDS, the top screen (256 x 192) or both (256 x 384), or
// either at a whole multiple of that size (taken from melonDS 1.0 RC by sampling each DS pixel's
// centre in a capture of its window). Only the pixels either side draws count (the background is
// black in both): `percent` of them must be within 3 five-bit steps per channel. The rest differ
// along polygon edges (the DS's edge rules) and checker boundaries (interpolation rounding):
// docs/learning/3d.html 5d, "Known differences". Skipped, with a note, while the screenshot is missing.
// Writes build/tests/NAME_pc.png either way, for a look by eye.
void compareWithMelonDs(const char *name, CubeScene scene, int percent)
{
    DisplayEmulator *d = threeDDisplay();
    if (scene == CubeScene::Rear)
        d->setRecipe(VramRecipe::allVram3D());
    d->setBackdrop(Engine::Main, 0);
    std::vector<uint32_t> words(2048);
    GeometryList gx(words.data(), int(words.size()));
    ThreeDState threeD;
    cubeList(gx, *d, scene, threeD);
    threeD.geometry = &gx;
    d->runGeometry(threeD);
    DisplayState state;
    state.threeD = threeD;
    RenderedScreens s;
    d->render(state, s.top.data(), s.bottom.data());
    if (scene == CubeScene::Still)
        CHECK(d->geometry().polygons().polygonCount == 3); // three faces face the camera

    std::vector<uint8_t> rgba(size_t(W * H * 4));
    for (int i = 0; i < W * H; i++)
    {
        rgba[size_t(i * 4)] = uint8_t(s.top[size_t(i)] >> 16);
        rgba[size_t(i * 4 + 1)] = uint8_t(s.top[size_t(i)] >> 8);
        rgba[size_t(i * 4 + 2)] = uint8_t(s.top[size_t(i)]);
        rgba[size_t(i * 4 + 3)] = 255;
    }
    char path[96];
    std::snprintf(path, sizeof path, "build/tests/%s_pc.png", name);
    lodepng::encode(path, rgba, W, H);

    std::vector<uint8_t> reference;
    unsigned rw = 0, rh = 0;
    std::snprintf(path, sizeof path, "tests/data/3d/%s_melonds.png", name);
    if (lodepng::decode(reference, rw, rh, path) != 0)
    {
        std::printf("  (skipped: %s missing; see docs/learning/3d.html 5e)\n", path);
        delete d;
        return;
    }
    const unsigned scale = rw / W;
    CHECK(scale >= 1 && rw == W * scale && (rh == H * scale || rh == 2 * H * scale));
    int drawn = 0, close = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            const size_t at = (size_t(y * scale) * rw + size_t(x * scale)) * 4;
            const uint32_t pc = s.top[size_t(y * W + x)];
            const int ds[3] = {reference[at] >> 3, reference[at + 1] >> 3, reference[at + 2] >> 3};
            const int ours[3] = {int((pc >> 19) & 31), int((pc >> 11) & 31), int((pc >> 3) & 31)};
            if (ds[0] + ds[1] + ds[2] <= 2 && ours[0] + ours[1] + ours[2] <= 2)
                continue; // background on both
            drawn++;
            close += std::abs(ds[0] - ours[0]) <= 3 && std::abs(ds[1] - ours[1]) <= 3 && std::abs(ds[2] - ours[2]) <= 3;
        }
    std::printf("  %s vs melonDS: %.2f %% of %d pixels within tolerance\n", name, 100.0 * close / drawn, drawn);
    CHECK(drawn > 0 && close * 100 >= drawn * percent);
    delete d;
}

} // namespace

// Measured 2026-11-30: 87.85 %, colours exact where pixels agree.
TEST(rendering_engine_cube_matches_melonds_within_tolerance) { compareWithMelonDs("cube_still", CubeScene::Still, 85); }
TEST(rendering_engine_edge_marking_matches_melonds) { compareWithMelonDs("cube_edges", CubeScene::Edges, 85); }
TEST(rendering_engine_antialiasing_matches_melonds) { compareWithMelonDs("cube_smooth", CubeScene::Smooth, 85); }
TEST(rendering_engine_shadow_volume_matches_melonds) { compareWithMelonDs("cube_shadow", CubeScene::Shadow, 85); }
TEST(rendering_engine_rear_plane_matches_melonds) { compareWithMelonDs("cube_rear", CubeScene::Rear, 85); }

TEST(display_emulator_captures_a_viewports_picture_into_texture_memory)
{
    DisplayEmulator *d = new DisplayEmulator();
    d->setRecipe(VramRecipe::viewport3D());
    ScreenPlan top;
    top.roles[0] = LayerRole::ThreeD;
    top.roles[1] = LayerRole::Off;
    top.roles[2] = top.roles[3] = LayerRole::Off;
    d->setPlan(Engine::Main, top);
    d->setBackdrop(Engine::Main, GREY);
    // A quad over the whole viewport (identity matrices): red in the scene's list, blue in the viewport's.
    auto fill = [](GeometryList &gx, uint16_t colour, bool viewport) {
        if (viewport)
            gx.viewport(0, 64, 127, 191); // the top left 128 x 128
        GxPolygonAttributes a;
        gx.polygonAttributes(a);
        gx.textureImage(0);
        gx.color(colour);
        gx.begin(GxPrimitive::Quads);
        for (Vector3 v : {Vector3{-1, -1, 0}, Vector3{1, -1, 0}, Vector3{1, 1, 0}, Vector3{-1, 1, 0}})
            gx.vertex(v);
        gx.end();
        gx.finish(GxSwap{});
    };
    std::vector<uint32_t> sceneWords(256), viewportWords(256);
    GeometryList sceneList(sceneWords.data(), int(sceneWords.size()));
    GeometryList viewportList(viewportWords.data(), int(viewportWords.size()));
    fill(sceneList, rgb15(31, 0, 0), false);
    fill(viewportList, rgb15(0, 0, 31), true);
    DisplayState state;
    RenderedScreens s;
    const uint32_t red = DisplayEmulator::toArgb(rgb15(31, 0, 0));
    const size_t inside = size_t(10 * W + 10), outside = size_t(150 * W + 200); // in and out of the square

    ThreeDState threeD; // the scene's frame: live, and captured for the next
    threeD.geometry = &sceneList;
    d->runGeometry(threeD);
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(s.top[inside] == red && s.top[outside] == red);

    threeD.geometry = &viewportList; // the viewport's: the screen shows the scene's capture, not the blue square
    threeD.viewport = 2;
    d->runGeometry(threeD);
    d->render(state, s.top.data(), s.bottom.data());
    CHECK(s.top[inside] == red && s.top[outside] == red);
    // Its picture is texture slot 1's third 32 KB: 128 texels a row, opaque blue (alpha bit set).
    const uint8_t *texels = d->textureMemory().data() + 128 * 1024 + 2 * 32 * 1024;
    auto texel = [&](int x, int y) { return uint16_t(texels[(y * 128 + x) * 2] | texels[(y * 128 + x) * 2 + 1] << 8); };
    CHECK(texel(0, 0) == (0x8000 | rgb15(0, 0, 31)) && texel(127, 127) == (0x8000 | rgb15(0, 0, 31)));
    CHECK(d->textureMemory()[128 * 1024 + 32 * 1024] == 0); // the second picture untouched
    delete d;
}
