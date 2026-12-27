// GeometryList: one frame's geometry commands for the 3D engine, packed as the hardware reads
// them (docs/learning/3d.html, section 4b), built by the CPU and sent whole: the DS feeds it to the
// geometry command FIFO by DMA, the PC host reads the same words (3D-5).
//
// Packed: up to four command codes in one word (the first in the low byte), then the
// parameters of each, in order:
//
//     [ 0x41 0x23 0x20 0x40 ] [ 0 = triangles ] [ colour ] [ x | y ] [ z ] [ ... ]
//       Begin  Color Vtx16 ...  Begin's param     Color's    Vertex16's two
//
// GBATEK: the last command of a group must have parameters. When it has none (End,
// MatrixPush, MatrixIdentity), the list adds one zero word after it, which the hardware
// takes as that parameter (were it read as a command word instead, it would be four NOPs).
//
// Calls (3D-9b): a mesh's commands are not copied in. callPacked() records a reference (where
// in the list, which words) and the list goes out as segments in order: its own words up to the
// first call, the called words, its own words up to the next call, ... (segment()). The DS sends
// each segment by its own DMA from where it is; the PC's geometry engine runs them in order. The
// called words must stay put until the frame is sent (ROM data does), and on the DS lie in main
// RAM (not DTCM: the DS send panics otherwise), flushed from the cache (DC_FlushRange) if the
// CPU wrote them at run time. Built-in and converted meshes are ROM data, never written.
//
// Memory: the words and the call table are the caller's (the stage's buffers, DL_GEOMETRY_WORDS
// and DL_GEOMETRY_CALLS; a test's arrays). A full list or table panics with the counts.
// clear() starts the next frame's; finish() ends one with SWAP_BUFFERS, after which nothing more
// may be added.
//
// The counters (polygons, vertices) are as submitted: before the hardware culls back faces
// and clips to the view, so an upper bound on the 2048 polygons and 6144 vertices a frame may
// hold. A primitive left unclosed (5 vertices of triangles) panics at the next Begin or at
// finish(): swapping with one would lock the 3D hardware until power-off.
//
// The typed methods are the commands of platform/three_d/gx_command.h by GBATEK's names; add() takes
// any command and its raw parameter words.

#pragma once

#include "duality/core/math/linalg/gx_matrix.h"
#include "duality/core/math/scalar/intrinsics.h" // DL_HOT
#include "duality/core/math/linalg/vector3.h"
#include "duality/platform/three_d/gx_command.h"

#include <cstdint>

constexpr int GX_MAX_POLYGONS = 2048; // a frame's polygon RAM
constexpr int GX_MAX_VERTICES = 6144; // a frame's vertex RAM

// A block of commands the list sends from where it is (callPacked).
struct GeometryCall
{
    int ownWordsBefore;     // the list's own words sent before it
    const uint32_t *words;  // a closed block (packed_command_writer.h)
    int wordCount;
};

// What one DMA sends: a run of the list's own words, or a called block. May be empty.
struct GeometrySegment
{
    const uint32_t *words;
    int wordCount;
};

class GeometryList
{
public:
    // `calls` may be null (callCapacity 0) for a list that only copies blocks in (appendPacked).
    GeometryList(uint32_t *words, int capacity, GeometryCall *calls = nullptr, int callCapacity = 0)
        : words_(words), capacity_(capacity), calls_(calls), callCapacity_(callCapacity)
    {
    }
    GeometryList(const GeometryList &) = delete;
    GeometryList &operator=(const GeometryList &) = delete;

    void clear();

    // Any command, with gxParameterCount(command) words from `parameters`.
    // In ITCM: every command of a frame goes through it (a particle quad is nine).
    DL_HOT void add(GxCommand command, const uint32_t *parameters = nullptr);

    // --- Matrices ---
    void matrixMode(GxMatrixMode mode) { add1(GxCommand::MatrixMode, uint32_t(mode)); }
    void matrixPush() { add(GxCommand::MatrixPush); }
    void matrixPop(int count = 1) { add1(GxCommand::MatrixPop, uint32_t(count) & 63u); }
    void matrixStore(int slot) { add1(GxCommand::MatrixStore, uint32_t(slot) & 31u); }
    void matrixRestore(int slot) { add1(GxCommand::MatrixRestore, uint32_t(slot) & 31u); }
    void matrixIdentity() { add(GxCommand::MatrixIdentity); }
    void matrixLoad(const GxMatrix4x4 &m) { addMatrix(GxCommand::MatrixLoad4x4, m.words); }
    void matrixLoad(const GxMatrix4x3 &m) { addMatrix(GxCommand::MatrixLoad4x3, m.words); }
    void matrixMultiply(const GxMatrix4x4 &m) { addMatrix(GxCommand::MatrixMultiply4x4, m.words); }
    void matrixMultiply(const GxMatrix4x3 &m) { addMatrix(GxCommand::MatrixMultiply4x3, m.words); }
    void matrixScale(const Vector3 &s);
    void matrixTranslate(const Vector3 &t);

    // --- Vertices and what they carry ---
    void begin(GxPrimitive primitive);
    void end() { add(GxCommand::End); }
    void color(uint16_t rgb) { add1(GxCommand::Color, rgb & 0x7FFFu); }
    void normal(const Vector3 &n) { add1(GxCommand::Normal, gxNormal(n.x.raw(), n.y.raw(), n.z.raw())); }
    // In 16ths of a texel (1.11.4).
    void texCoord(int32_t s16, int32_t t16) { add1(GxCommand::TexCoord, gxTexCoord(s16, t16)); }
    // A vertex (VTX_16): each axis within -8 .. 8 (panics outside).
    void vertex(const Vector3 &v);
    // A vertex sharing z with the one before (VTX_XY: one word), raw 4.12 within -8 .. 8.
    void vertexXY(int32_t xRaw, int32_t yRaw)
    {
        add1(GxCommand::VertexXY, gxVertex16XY(xRaw, yRaw));
    }
    // One coloured, textured corner after another, four times (inside Begin(Quads) .. End): COLOR, then
    // TEXCOORD and VTX_16 per corner, the words add() would write. One check of the room for all nine
    // commands: a particle system writes hundreds a frame. `texCoords` are gxTexCoord() words, `corners`
    // two words each (gxVertex16XY, gxVertex16Z). With `newAttributes` (gxPolygonAttributes()),
    // POLYGON_ATTR and BEGIN(Quads) go first: they take effect at a BEGIN, and translucent quads that
    // overlap need polygon IDs that differ, so most particles have attributes of their own.
    DL_HOT void colouredQuad(uint16_t rgb, const uint32_t texCoords[4], const uint32_t corners[8],
                             const uint32_t *newAttributes = nullptr);
    // At most the words colouredQuad() writes: 15 parameters, 3 command words and a dummy parameter.
    static constexpr int COLOURED_QUAD_WORDS = 19;
    // Room left, in words (a frame's list has DL_GEOMETRY_WORDS).
    int wordsLeft() const { return capacity_ - count_; }

    // --- Polygon state ---
    void polygonAttributes(const GxPolygonAttributes &a) { add1(GxCommand::PolygonAttributes, gxPolygonAttributes(a)); }
    void textureImage(uint32_t encoded) { add1(GxCommand::TextureImage, encoded); } // gxTextureImage()
    void paletteBase(uint32_t encoded) { add1(GxCommand::PaletteBase, encoded); }   // gxPaletteBase()
    void viewport(int x1, int y1, int x2, int y2) { add1(GxCommand::Viewport, gxViewport(x1, y1, x2, y2)); }
    // The whole screen's view: VIEWPORT 0..255 x 0..191, then `projection` loaded (the matrix mode left
    // at Projection). Remembered, so drawHalf can rewrite both words in place; once per list.
    void screenView(const GxMatrix4x4 &projection);
    // Another projection of the same view (a sky's, Projection::atTheBack), loaded into the current
    // matrix mode and remembered so drawHalf narrows it the same way. At most MAX_VIEW_PROJECTIONS with
    // screenView's.
    static constexpr int MAX_VIEW_PROJECTIONS = 2;
    void viewProjection(const GxMatrix4x4 &projection);
    // Multipass (3D-16): the list, finished or not, now draws `half` of what screenView set up: the
    // viewport x 0..127 or 128..255, and the projection's clip x made 2x + w (left) or 2x - w (right),
    // which stretches that half of the view over the half viewport. Doubling and adding w are exact, so
    // the halves keep the whole projection's rounding and meet without a step. Whole: as it was.
    // A list without a screenView (raw commands only) is left as it is.
    void drawHalf(ScreenHalf half);

    // --- Tests (platform::runGeometryTests) ---
    // What GBATEK asks before box tests: polygons crossing the far plane and 1-dot polygons enabled,
    // applied by an empty BEGIN / END.
    void prepareBoxTests();
    // BOX_TEST, raw 1.3.12 (corner + size within 16 bits; panics outside).
    void boxTest(int32_t x, int32_t y, int32_t z, int32_t width, int32_t height, int32_t depth);
    // POS_TEST: a point within -8 .. 8 (panics outside).
    void positionTest(const Vector3 &p);

    // --- Lights and materials (gx_command.h's encodings) ---
    void lightVector(int light, const Vector3 &d) { add1(GxCommand::LightVector, gxLightVector(light, d.x.raw(), d.y.raw(), d.z.raw())); }
    void lightColor(int light, uint16_t rgb) { add1(GxCommand::LightColor, gxLightColor(light, rgb)); }
    void diffuseAmbient(uint16_t diffuse, uint16_t ambient, bool diffuseAsColor = false)
    {
        add1(GxCommand::DiffuseAmbient, gxDiffuseAmbient(diffuse, ambient, diffuseAsColor));
    }
    void specularEmission(uint16_t specular, uint16_t emission, bool shininessTable = false)
    {
        add1(GxCommand::SpecularEmission, gxSpecularEmission(specular, emission, shininessTable));
    }

    // A block packed beforehand (PackedCommandWriter: a mesh's commands), copied in whole, with the
    // polygons and vertices it holds. It must be closed (its primitives ended, its last group's
    // dummy parameter included); none may be open here.
    void appendPacked(const uint32_t *words, int count, int polygons, int vertices);
    // The same block sent from where it is, not copied (a call: see the top). Same rules; the
    // words must outlive the frame's send. Panics when the call table is full.
    void callPacked(const uint32_t *words, int count, int polygons, int vertices);

    // Ends the frame's list: SWAP_BUFFERS. Panics if a primitive is unclosed.
    void finish(const GxSwap &swap);

    // --- Reading ---
    // The list's own words (without the called blocks: send it by segments).
    const uint32_t *words() const { return words_; }
    int wordCount() const { return count_; }
    int capacity() const { return capacity_; }
    // What goes to the hardware, in order: 2 x callCount() + 1 segments (own words, a call, own
    // words, ..., own words ending with SWAP_BUFFERS), some possibly empty.
    int segmentCount() const { return 2 * callCount_ + 1; }
    GeometrySegment segment(int index) const;
    int callCount() const { return callCount_; }
    int callCapacity() const { return callCapacity_; }
    int wordsSent() const { return count_ + calledWords_; } // own and called
    bool empty() const { return count_ == 0; }
    bool finished() const { return finished_; }
    int polygons() const { return polygons_ + gxPolygons(primitive_, primitiveVertices_); }
    int vertices() const { return vertices_; }
    int commands() const { return commands_; }

private:
    void add1(GxCommand command, uint32_t parameter) { add(command, &parameter); }
    void addMatrix(GxCommand command, const int32_t *words);
    DL_HOT_HELPER void push(uint32_t word);
    DL_HOT_HELPER void needRoom(int words) const; // panics when the list can't take `words` more
    // A command and its n parameters into the open group (a new one when it's full); room checked before.
    DL_HOT_HELPER void pack(GxCommand command, const uint32_t *parameters, int n);
    void closePrimitive(); // counts it, checks it was complete

    void closeGroupForBlock(); // before a block: the open group's dummy parameter

    uint32_t *words_;
    int capacity_;
    GeometryCall *calls_;
    int callCapacity_;
    int callCount_ = 0;
    int calledWords_ = 0;
    int count_ = 0;
    int header_ = -1;      // the open group's command word, or -1
    int slot_ = 4;         // commands in the open group (4: none open)
    bool lastHasParameters_ = true;
    bool finished_ = false;
    bool inPrimitive_ = false;
    int viewportWord_ = -1;      // screenView's VIEWPORT parameter, or -1
    int projectionCount_ = 0;    // screenView's projection, then viewProjection's
    int projectionWords_[MAX_VIEW_PROJECTIONS] = {}; // each matrix's first word
    GxMatrix4x4 projections_[MAX_VIEW_PROJECTIONS];  // the whole screen's, as given
    GxPrimitive primitive_ = GxPrimitive::Triangles;
    int primitiveVertices_ = 0;
    int polygons_ = 0, vertices_ = 0, commands_ = 0;
};
