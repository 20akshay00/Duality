// Tests for GeometryEngine (platform/pc): the PC host's model of the DS geometry engine. Each
// test pins down one rule, against results worked by hand from GBATEK's formulas (and, where
// GBATEK is silent, the choices listed in geometry_engine.h).

#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/pc/ds_display/polygon_clipper.h"
#include "tests/check.h"

#include <initializer_list>

namespace {

constexpr int32_t ONE = 4096;

void run(GeometryEngine &e, GxCommand c, std::initializer_list<uint32_t> parameters = {})
{
    uint32_t p[32] = {};
    int i = 0;
    for (uint32_t v : parameters)
        p[i++] = v;
    e.execute(c, p);
}
void vertex(GeometryEngine &e, int32_t x, int32_t y, int32_t z) // raw 1.3.12
{
    run(e, GxCommand::Vertex16, {gxVertex16XY(x, y), gxVertex16Z(z)});
}
void swap(GeometryEngine &e) { run(e, GxCommand::SwapBuffers, {0}); }
void attributes(GeometryEngine &e, GxPolygonAttributes a = {}) { run(e, GxCommand::PolygonAttributes, {gxPolygonAttributes(a)}); }
void begin(GeometryEngine &e, GxPrimitive p) { run(e, GxCommand::Begin, {uint32_t(p)}); }
void mode(GeometryEngine &e, GxMatrixMode m) { run(e, GxCommand::MatrixMode, {uint32_t(m)}); }

// An engine ready to draw: identity matrices, front faces, solid.
GeometryEngine ready()
{
    GeometryEngine e;
    attributes(e);
    return e;
}

const GxScreenVertex &corner(const PolygonList &list, int polygon, int k)
{
    return list.vertices[list.polygons[polygon].vertices[k]];
}

} // namespace

// --- Matrices ------------------------------------------------------------------------------

TEST(geometry_engine_clip_matrix_is_position_times_projection)
{
    GeometryEngine e;
    mode(e, GxMatrixMode::Projection);
    run(e, GxCommand::MatrixScale, {2 * ONE, 2 * ONE, 2 * ONE});
    mode(e, GxMatrixMode::Position);
    run(e, GxCommand::MatrixTranslate, {ONE, 0, 0});
    // [x y z 1] * T * S: the translation is scaled too.
    const GxMatrix4x4 &c = e.clipMatrix();
    CHECK(c.words[0] == 2 * ONE && c.words[12] == 2 * ONE && c.words[15] == ONE);
    // And a point through it (POS_TEST): (1, 0, 0) -> ((1 + 1) * 2, 0, 0, 1).
    run(e, GxCommand::PositionTest, {gxVertex16XY(ONE, 0), 0});
    CHECK(e.positionTestResult()[0] == 4 * ONE && e.positionTestResult()[3] == ONE);
}

TEST(geometry_engine_products_truncate_toward_minus_infinity)
{
    GeometryEngine e;
    mode(e, GxMatrixMode::Position);
    run(e, GxCommand::MatrixScale, {3, uint32_t(-3), ONE});
    run(e, GxCommand::MatrixScale, {ONE / 2, ONE / 2, ONE});
    CHECK(e.positionMatrix().words[0] == 1);  // 1.5 steps -> 1
    CHECK(e.positionMatrix().words[5] == -2); // -1.5 steps -> -2
}

TEST(geometry_engine_mode_2_scales_the_position_matrix_only)
{
    GeometryEngine e;
    mode(e, GxMatrixMode::PositionVector);
    run(e, GxCommand::MatrixScale, {2 * ONE, 2 * ONE, 2 * ONE});
    CHECK(e.positionMatrix().words[0] == 2 * ONE && e.vectorMatrix().words[0] == ONE);
    run(e, GxCommand::MatrixTranslate, {ONE, 0, 0});
    CHECK(e.positionMatrix().words[12] == 2 * ONE && e.vectorMatrix().words[12] == ONE); // both
    mode(e, GxMatrixMode::Position); // mode 1: the position matrix alone
    run(e, GxCommand::MatrixIdentity);
    CHECK(e.positionMatrix().words[12] == 0 && e.vectorMatrix().words[12] == ONE);
}

TEST(geometry_engine_matrix_stacks)
{
    GeometryEngine e;
    mode(e, GxMatrixMode::Position); // mode 1 pushes the vector matrix too
    run(e, GxCommand::MatrixPush);
    run(e, GxCommand::MatrixTranslate, {ONE, 0, 0});
    run(e, GxCommand::MatrixStore, {5});
    run(e, GxCommand::MatrixPop, {1});
    CHECK(e.positionMatrix().words[12] == 0 && e.positionStackLevel() == 0);
    run(e, GxCommand::MatrixRestore, {5});
    CHECK(e.positionMatrix().words[12] == ONE && !e.stackError());

    // 31 slots: the 32nd push writes slot 31, which sets the error flag.
    for (int i = 0; i < 31; i++)
        run(e, GxCommand::MatrixPush);
    CHECK(!e.stackError() && e.positionStackLevel() == 31 % 32);
    run(e, GxCommand::MatrixPush);
    CHECK(e.stackError());
    e.acknowledgeStackError();
    run(e, GxCommand::MatrixPop, {uint32_t(-2) & 63}); // a negative pop: re-reads pushed slots
    CHECK(e.positionStackLevel() == 34 % 32 && e.stackError());

    // The projection stack holds one matrix.
    e.reset();
    mode(e, GxMatrixMode::Projection);
    run(e, GxCommand::MatrixPush);
    CHECK(!e.stackError() && e.projectionStackLevel() == 1);
    run(e, GxCommand::MatrixPush);
    CHECK(e.stackError());
}

// --- Polygons ------------------------------------------------------------------------------

TEST(geometry_engine_viewport_puts_the_view_volume_on_the_screen)
{
    GeometryEngine e = ready();
    begin(e, GxPrimitive::Triangles);
    vertex(e, -ONE, -ONE, 0);
    vertex(e, ONE, -ONE, 0);
    vertex(e, 0, ONE, 0);
    swap(e);
    const PolygonList &list = e.polygons();
    CHECK(list.polygonCount == 1 && list.vertexCount == 3);
    // y up in clip space, down on the screen; the far edges one past the last pixel.
    CHECK(corner(list, 0, 0).x == 0 && corner(list, 0, 0).y == 192);
    CHECK(corner(list, 0, 1).x == 256 && corner(list, 0, 1).y == 192);
    CHECK(corner(list, 0, 2).x == 128 && corner(list, 0, 2).y == 0);
    CHECK(corner(list, 0, 0).depth == 0x3FFFu * 0x200 && corner(list, 0, 0).w == ONE); // z = 0: mid-depth
    CHECK(corner(list, 0, 0).r == 63); // the power-on colour: white
    CHECK(list.polygons[0].front);
}

TEST(geometry_engine_a_smaller_viewport)
{
    GeometryEngine e = ready();
    run(e, GxCommand::Viewport, {gxViewport(64, 0, 127, 63)}); // 64 x 64, bottom-left quarter-ish
    begin(e, GxPrimitive::Triangles);
    vertex(e, -ONE, -ONE, 0);
    vertex(e, ONE, -ONE, 0);
    vertex(e, ONE, ONE, 0);
    swap(e);
    const PolygonList &list = e.polygons();
    CHECK(corner(list, 0, 0).x == 64 && corner(list, 0, 0).y == 192);
    CHECK(corner(list, 0, 2).x == 128 && corner(list, 0, 2).y == 128);
}

TEST(geometry_engine_culls_by_the_attributes_latched_at_begin)
{
    GeometryEngine e = ready();
    begin(e, GxPrimitive::Triangles);
    vertex(e, -ONE, -ONE, 0); // clockwise: a back face
    vertex(e, 0, ONE, 0);
    vertex(e, ONE, -ONE, 0);
    GxPolygonAttributes both;
    both.back = true;
    attributes(e, both); // pending until the next Begin
    vertex(e, -ONE, -ONE, 0);
    vertex(e, 0, ONE, 0);
    vertex(e, ONE, -ONE, 0);
    CHECK(e.building().polygonCount == 0);
    begin(e, GxPrimitive::Triangles);
    vertex(e, -ONE, -ONE, 0);
    vertex(e, 0, ONE, 0);
    vertex(e, ONE, -ONE, 0);
    CHECK(e.building().polygonCount == 1 && !e.building().polygons[0].front);
    // A line segment (zero area) is drawn whatever the faces.
    attributes(e, GxPolygonAttributes{.front = false});
    begin(e, GxPrimitive::Triangles);
    vertex(e, 0, 0, 0);
    vertex(e, ONE / 2, 0, 0);
    vertex(e, ONE / 2, 0, 0);
    CHECK(e.building().polygonCount == 2);
}

TEST(geometry_engine_strips_share_vertices)
{
    GeometryEngine e = ready();
    begin(e, GxPrimitive::TriangleStrip); // 0 1 2, then 1 2 3 (clockwise, stored as 2 1 3)
    vertex(e, 0, 0, 0);
    vertex(e, ONE / 2, 0, 0);
    vertex(e, 0, ONE / 2, 0);
    vertex(e, ONE / 2, ONE / 2, 0);
    const PolygonList &strip = e.building();
    CHECK(strip.polygonCount == 2 && strip.vertexCount == 4);
    CHECK(strip.polygons[0].front && strip.polygons[1].front);
    CHECK(strip.polygons[1].vertices[0] == 2 && strip.polygons[1].vertices[1] == 1 &&
          strip.polygons[1].vertices[2] == 3);
    swap(e);

    begin(e, GxPrimitive::QuadStrip); // 0 1 3 2, then 2 3 5 4: pairs top, bottom
    for (int i = 0; i < 3; i++)
    {
        vertex(e, ONE * i / 4, ONE / 2, 0);
        vertex(e, ONE * i / 4, 0, 0);
    }
    CHECK(e.building().polygonCount == 2 && e.building().vertexCount == 6);
    swap(e);

    begin(e, GxPrimitive::Triangles); // separate triangles store all their vertices
    for (int i = 0; i < 2; i++)
    {
        vertex(e, 0, 0, 0);
        vertex(e, ONE / 2, 0, 0);
        vertex(e, 0, ONE / 2, 0);
    }
    CHECK(e.building().polygonCount == 2 && e.building().vertexCount == 6);
}

TEST(geometry_engine_a_culled_strip_polygon_breaks_the_sharing)
{
    GeometryEngine e = ready();
    begin(e, GxPrimitive::TriangleStrip);
    vertex(e, 0, 0, 0);
    vertex(e, ONE / 2, 0, 0);
    vertex(e, 0, ONE / 2, 0);
    vertex(e, -ONE / 2, -ONE / 2, 0); // folds back: 2 1 3 turns clockwise -> culled
    vertex(e, ONE / 2, 0, 0);         // 2 3 4: anticlockwise, but its neighbour wasn't stored
    const PolygonList &list = e.building();
    CHECK(list.polygonCount == 2 && list.vertexCount == 6);
}

TEST(geometry_engine_clips_to_the_view_volume)
{
    GeometryEngine e = ready();
    begin(e, GxPrimitive::Triangles);
    run(e, GxCommand::Color, {31});
    vertex(e, 0, 0, 0);
    run(e, GxCommand::Color, {0});
    vertex(e, 2 * ONE, 0, 0); // beyond the right plane
    run(e, GxCommand::Color, {31});
    vertex(e, 0, ONE, 0);
    const PolygonList &list = e.building();
    // The corner beyond x = w becomes two: (1, 0) and (1, 0.5).
    CHECK(list.polygonCount == 1 && list.vertexCount == 4 && list.polygons[0].vertexCount == 4);
    CHECK(corner(list, 0, 0).x == 128 && corner(list, 0, 0).y == 96);
    CHECK(corner(list, 0, 1).x == 256 && corner(list, 0, 1).y == 96);
    CHECK(corner(list, 0, 2).x == 256 && corner(list, 0, 2).y == 48);
    CHECK(corner(list, 0, 3).x == 128 && corner(list, 0, 3).y == 0);
    // Colour halfway: 63 + (0 - 63) / 2, truncated toward zero.
    CHECK(corner(list, 0, 1).r == 32 && corner(list, 0, 2).r == 32);

    // Wholly outside: nothing stored.
    begin(e, GxPrimitive::Triangles);
    vertex(e, 2 * ONE, 0, 0);
    vertex(e, 3 * ONE, 0, 0);
    vertex(e, 2 * ONE, ONE, 0);
    CHECK(list.polygonCount == 1 && list.vertexCount == 4);
}

TEST(geometry_engine_far_plane_hides_or_clips)
{
    GeometryEngine e = ready();
    begin(e, GxPrimitive::Triangles);
    vertex(e, 0, 0, 0);
    vertex(e, ONE / 2, 0, 2 * ONE); // beyond the far plane (z > w)
    vertex(e, 0, ONE / 2, 0);
    CHECK(e.building().polygonCount == 0);
    attributes(e, GxPolygonAttributes{.farPlaneClipped = true});
    begin(e, GxPrimitive::Triangles);
    vertex(e, 0, 0, 0);
    vertex(e, ONE / 2, 0, 2 * ONE);
    vertex(e, 0, ONE / 2, 0);
    CHECK(e.building().polygonCount == 1 && e.building().polygons[0].vertexCount == 4);
}

TEST(geometry_engine_hides_far_one_dot_polygons_when_asked)
{
    GeometryEngine e = ready();
    e.setOneDotDepth(0); // every w is further
    begin(e, GxPrimitive::Triangles);
    for (int i = 0; i < 3; i++)
        vertex(e, 0, 0, 0);
    CHECK(e.building().polygonCount == 1); // shown: the default attributes say so
    attributes(e, GxPolygonAttributes{.oneDotShown = false});
    begin(e, GxPrimitive::Triangles);
    for (int i = 0; i < 3; i++)
        vertex(e, 0, 0, 0);
    CHECK(e.building().polygonCount == 1);
}

TEST(geometry_engine_drops_polygons_past_the_ram)
{
    GeometryEngine e = ready();
    begin(e, GxPrimitive::Triangles);
    for (int i = 0; i < GX_MAX_POLYGONS + 2; i++)
    {
        vertex(e, 0, 0, 0);
        vertex(e, ONE / 2, 0, 0);
        vertex(e, 0, ONE / 2, 0);
    }
    swap(e);
    CHECK(e.polygons().polygonCount == GX_MAX_POLYGONS && e.polygons().vertexCount == GX_MAX_VERTICES);
    CHECK(e.polygons().overflow);
    swap(e); // the next frame starts empty
    CHECK(e.polygons().polygonCount == 0 && !e.polygons().overflow);
}

// --- Vertex commands ------------------------------------------------------------------------

TEST(geometry_engine_short_vertex_commands_reuse_the_last_vertex)
{
    GeometryEngine e = ready();
    run(e, GxCommand::PositionTest, {gxVertex16XY(0, 0), gxVertex16Z(ONE / 2)}); // sets the last vertex
    begin(e, GxPrimitive::Triangles);
    run(e, GxCommand::VertexXY, {gxVertex16XY(0, 0)});         // z from POS_TEST: 0.5
    run(e, GxCommand::VertexDiff, {511u});                     // x + 511/4096
    run(e, GxCommand::Vertex10, {32u << 10 | 32u << 20}); // (0, 0.5, 0.5) in 1.3.6
    const PolygonList &list = e.building();
    CHECK(list.polygonCount == 1);
    CHECK(corner(list, 0, 0).x == 128 && corner(list, 0, 0).y == 96);
    CHECK(corner(list, 0, 0).depth == uint32_t(0x2000 + 0x3FFF) * 0x200); // z = 0.5
    CHECK(corner(list, 0, 1).x == int32_t((511 + ONE) * 256 / (2 * ONE)));  // 143
    CHECK(corner(list, 0, 2).y == 48 && corner(list, 0, 2).depth == corner(list, 0, 0).depth);
}

// --- Lighting -------------------------------------------------------------------------------

TEST(geometry_engine_lights_at_normal_with_the_latched_light_bits)
{
    GeometryEngine e = ready();
    mode(e, GxMatrixMode::PositionVector);
    run(e, GxCommand::LightVector, {gxNormal(0, 0, -ONE)});            // light 0 shines into the screen
    run(e, GxCommand::LightColor, {31 | 31 << 5 | 31 << 10});          // white
    run(e, GxCommand::DiffuseAmbient, {31});                            // red diffuse, no ambient
    run(e, GxCommand::SpecularEmission, {uint32_t(2) << 16});          // emission red 2
    attributes(e, GxPolygonAttributes{.lights = 1});
    run(e, GxCommand::Normal, {gxNormal(0, 0, ONE)}); // facing the camera; light bits not latched yet
    CHECK(e.colorR() == 5 && e.colorG() == 0);       // emission only: 2 -> 5
    begin(e, GxPrimitive::Triangles);
    run(e, GxCommand::Normal, {gxNormal(0, 0, ONE)});
    // Diffuse level -(L . N) = 4096 * 4088 >> 12 = 4088; 31 * 31 * 4088 >> 17 = 29; + 2 = 31.
    CHECK(e.colorR() == 63 && e.colorG() == 0);
    run(e, GxCommand::SpecularEmission, {0});
    run(e, GxCommand::Normal, {gxNormal(0, 0, ONE)});
    CHECK(e.colorR() == 29 * 2 + 1);
    run(e, GxCommand::Normal, {gxNormal(0, 0, -ONE)}); // facing away: no diffuse
    CHECK(e.colorR() == 0);
    // Specular: the half vector of light and line of sight is (0, 0, -1); level 4088,
    // shininess 4088^2 >> 12 = 4080; 31 * 31 * 4080 >> 17 = 29.
    run(e, GxCommand::DiffuseAmbient, {0});
    run(e, GxCommand::SpecularEmission, {31u << 5});
    run(e, GxCommand::Normal, {gxNormal(0, 0, ONE)});
    CHECK(e.colorG() == 29 * 2 + 1 && e.colorR() == 0);
    // "Set vertex color": DIF_AMB bit 15 sets the colour as COLOR would.
    run(e, GxCommand::DiffuseAmbient, {0x8000u | 31u << 10});
    CHECK(e.colorB() == 63 && e.colorG() == 0);
}

TEST(geometry_engine_shininess_table)
{
    GeometryEngine e = ready();
    mode(e, GxMatrixMode::PositionVector);
    run(e, GxCommand::LightVector, {gxNormal(0, 0, -ONE)});
    run(e, GxCommand::LightColor, {31});
    uint32_t table[32] = {};
    table[31] = 0x80u << 24; // entry 127: 0.5
    e.execute(GxCommand::Shininess, table);
    run(e, GxCommand::SpecularEmission, {31u | 0x8000u});
    attributes(e, GxPolygonAttributes{.lights = 1});
    begin(e, GxPrimitive::Triangles);
    run(e, GxCommand::Normal, {gxNormal(0, 0, ONE)}); // shininess 4080 -> entry 127 -> 0.5
    CHECK(e.colorR() == ((31 * 31 * 2048) >> 17) * 2 + 1);
}

// --- Texture coordinates --------------------------------------------------------------------

TEST(geometry_engine_texture_coordinate_modes)
{
    GeometryEngine e = ready();
    mode(e, GxMatrixMode::Texture);
    run(e, GxCommand::MatrixScale, {2 * ONE, 2 * ONE, ONE});
    GxTextureImage image;
    run(e, GxCommand::TexCoord, {gxTexCoord(16, 32)});
    CHECK(e.texS() == 16 && e.texT() == 32); // mode 0: as given
    image.source = GxTexCoordSource::TexCoord;
    run(e, GxCommand::TextureImage, {gxTextureImage(image)});
    run(e, GxCommand::TexCoord, {gxTexCoord(16, 32)});
    CHECK(e.texS() == 32 && e.texT() == 64); // mode 1: through the matrix
    run(e, GxCommand::MatrixTranslate, {ONE, 0, 0}); // row 3: m12 = 2.0 after the scale
    run(e, GxCommand::TexCoord, {gxTexCoord(16, 32)});
    CHECK(e.texS() == 32 + 2); // the translation row times 1/16: 2.0 -> two 16ths of a texel

    // Mode 3: (Vx Vy Vz 1) with the bottom row replaced by the TEXCOORD.
    run(e, GxCommand::MatrixIdentity);
    image.source = GxTexCoordSource::Vertex;
    run(e, GxCommand::TextureImage, {gxTextureImage(image)});
    run(e, GxCommand::TexCoord, {gxTexCoord(16, 0)});
    vertex(e, ONE, 0, 0); // 1.0 * 1.0 -> one texel (16), plus the TEXCOORD's 16
    CHECK(e.texS() == 32 && e.texT() == 0);

    // Mode 2: (Nx Ny Nz 1), the normal before the directional matrix.
    image.source = GxTexCoordSource::Normal;
    run(e, GxCommand::TextureImage, {gxTextureImage(image)});
    run(e, GxCommand::MatrixScale, {32 * ONE, ONE, ONE}); // 32.0
    run(e, GxCommand::Normal, {gxNormal(ONE, 0, 0)});     // 511/512 * 32 texels = 511 16ths
    CHECK(e.texS() == 16 + 511);
}

// --- Tests ----------------------------------------------------------------------------------

TEST(geometry_engine_box_test)
{
    GeometryEngine e;
    auto box = [&](int32_t x, int32_t y, int32_t z, int32_t w, int32_t h, int32_t d) {
        run(e, GxCommand::BoxTest,
            {uint32_t(x & 0xFFFF) | uint32_t(y & 0xFFFF) << 16, uint32_t(z & 0xFFFF) | uint32_t(w & 0xFFFF) << 16,
             uint32_t(h & 0xFFFF) | uint32_t(d & 0xFFFF) << 16});
        return e.boxTestResult();
    };
    CHECK(box(-ONE / 2, -ONE / 2, -ONE / 2, ONE, ONE, ONE));        // inside
    CHECK(box(-2 * ONE, -ONE / 4, -ONE / 4, 4 * ONE, ONE / 2, ONE / 2)); // a bar through it, no corner in
    CHECK(!box(2 * ONE, 0, 0, ONE, ONE, ONE));                       // beside it
    CHECK(!box(-4 * ONE, -4 * ONE, -4 * ONE, 8 * ONE - 1, 8 * ONE - 1, 8 * ONE - 1)); // the view inside the box
}

TEST(geometry_engine_vector_test_reads_plus_one_as_minus_one)
{
    GeometryEngine e;
    run(e, GxCommand::VectorTest, {gxNormal(ONE / 2, 0, 0)});
    CHECK(e.vectorTestResult()[0] == 2048 && e.vectorTestResult()[1] == 0);
    mode(e, GxMatrixMode::PositionVector);
    uint32_t m[16] = {};
    m[0] = m[5] = m[10] = m[15] = 4105; // 4088 * 4105 >> 12 = 4096
    e.execute(GxCommand::MatrixLoad4x4, m);
    run(e, GxCommand::VectorTest, {gxNormal(ONE, 0, 0)});
    CHECK(e.vectorTestResult()[0] == -ONE);
}

// --- The packed list ------------------------------------------------------------------------

TEST(geometry_engine_reads_a_packed_list)
{
    uint32_t words[256];
    GeometryList list(words, 256);
    list.polygonAttributes({});
    list.matrixMode(GxMatrixMode::PositionVector);
    list.matrixPush(); // a group ending without parameters: a dummy word follows
    list.matrixIdentity();
    list.matrixTranslate({fx12(0), fx12(0), fx12::fromRaw(-ONE / 2)});
    list.begin(GxPrimitive::Quads);
    list.color(0x7C00); // blue
    list.vertex({fx12::fromRaw(-ONE / 2), fx12::fromRaw(-ONE / 2), fx12(0)});
    list.vertex({fx12::fromRaw(ONE / 2), fx12::fromRaw(-ONE / 2), fx12(0)});
    list.vertex({fx12::fromRaw(ONE / 2), fx12::fromRaw(ONE / 2), fx12(0)});
    list.vertex({fx12::fromRaw(-ONE / 2), fx12::fromRaw(ONE / 2), fx12(0)});
    list.end();
    list.matrixPop();
    list.finish({false, true});

    GeometryEngine e;
    e.run(list.words(), list.wordCount());
    const PolygonList &out = e.polygons();
    CHECK(out.polygonCount == 1 && out.vertexCount == 4);
    CHECK(out.swap.wBuffer && !out.swap.manualSort);
    CHECK(corner(out, 0, 0).x == 64 && corner(out, 0, 0).y == 144 && corner(out, 0, 0).b == 63);
    CHECK(corner(out, 0, 0).depth == uint32_t(-0x2000 + 0x3FFF) * 0x200); // z = -0.5
    CHECK(e.positionStackLevel() == 0 && e.positionMatrix().words[14] == 0); // popped
    CHECK(e.building().polygonCount == 0);
}

// examples/features_3d's list: a cube of side 2 at z = -4 under a 70-degree perspective.
TEST(geometry_engine_keeps_the_cubes_visible_faces)
{
    static constexpr int8_t FACES[6][4][3] = {
        {{-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}},     {{1, -1, -1}, {-1, -1, -1}, {-1, 1, -1}, {1, 1, -1}},
        {{1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {1, 1, 1}},     {{-1, -1, -1}, {-1, -1, 1}, {-1, 1, 1}, {-1, 1, -1}},
        {{-1, 1, 1}, {1, 1, 1}, {1, 1, -1}, {-1, 1, -1}},     {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}},
    };
    auto frame = [](GeometryEngine &e, EulerAngles angles, bool backFaces) {
        uint32_t words[512];
        GeometryList list(words, 512);
        list.viewport(0, 0, 255, 191);
        list.matrixMode(GxMatrixMode::Projection);
        list.matrixLoad(Projection::createPerspective(6372, fx12(4) / 3, 0.25_fx, 32_fx).toGx());
        list.matrixMode(GxMatrixMode::PositionVector);
        Transform3D model;
        model.basis = Basis::fromEuler(angles);
        model.origin = Vector3{0, 0, -4};
        list.matrixLoad(model.toGx());
        GxPolygonAttributes a;
        a.back = backFaces;
        list.polygonAttributes(a);
        list.begin(GxPrimitive::Quads);
        for (const auto &face : FACES)
            for (const auto &c : face)
                list.vertex(Vector3{c[0], c[1], c[2]});
        list.end();
        list.finish({});
        e.run(list.words(), list.wordCount());
        return &e.polygons();
    };
    GeometryEngine e;
    const PolygonList *seen = frame(e, {}, false); // straight on: the near face only
    CHECK(seen->polygonCount == 1 && seen->vertexCount == 4 && seen->polygons[0].front);
    const int left = corner(*seen, 0, 0).x, right = corner(*seen, 0, 1).x;
    CHECK(left > 64 && right < 192 && left + right >= 255 && left + right <= 257); // centred
    CHECK(corner(*seen, 0, 0).y > corner(*seen, 0, 3).y); // y down: the bottom corner first

    seen = frame(e, EulerAngles{2048, 4096, 0}, false); // turned: three faces
    CHECK(seen->polygonCount == 3 && seen->vertexCount == 12);
    seen = frame(e, EulerAngles{2048, 4096, 0}, true); // back faces too
    CHECK(seen->polygonCount == 6 && seen->vertexCount == 24);
    int front = 0;
    for (int i = 0; i < 6; i++)
        front += seen->polygons[i].front;
    CHECK(front == 3);
}

// --- The clipper alone ----------------------------------------------------------------------

TEST(polygon_clipper_a_quad_through_every_plane_has_at_most_ten_vertices)
{
    // A quad tilted through the whole volume, larger than it in every direction.
    const GxClipVertex quad[4] = {{-3 * ONE, -2 * ONE, -3 * ONE, ONE},
                                  {3 * ONE, -3 * ONE, -ONE, ONE},
                                  {2 * ONE, 3 * ONE, 3 * ONE, ONE},
                                  {-3 * ONE, 2 * ONE, ONE, ONE}};
    GxClipVertex out[polygon_clipper::MAX_VERTICES];
    const int n = polygon_clipper::clip(quad, 4, out);
    CHECK(n >= 3 && n <= polygon_clipper::MAX_VERTICES);
    CHECK(polygon_clipper::inside(out, n)); // every new vertex on or inside the planes
    CHECK(!polygon_clipper::inside(quad, 4) && polygon_clipper::crossesFarPlane(quad, 4));
}
