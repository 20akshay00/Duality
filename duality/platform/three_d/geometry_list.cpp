#include "duality/platform/three_d/geometry_list.h"

#include "duality/core/assert.h"

void GeometryList::clear()
{
    count_ = 0;
    header_ = -1;
    slot_ = 4;
    lastHasParameters_ = true;
    finished_ = false;
    inPrimitive_ = false;
    primitiveVertices_ = 0;
    polygons_ = vertices_ = commands_ = 0;
    callCount_ = calledWords_ = 0;
    viewportWord_ = -1;
    projectionCount_ = 0;
}

// inline on these three: always_inline (DL_HOT_HELPER) needs it.
inline void GeometryList::needRoom(int words) const
{
    DL_ASSERT(count_ + words <= capacity_,
              "3D command list full: %d words (%d polygons, %d vertices so far); raise it in Project "
              "Settings > Engine limits > 3D command list",
              capacity_, polygons(), vertices_);
}

inline void GeometryList::push(uint32_t word)
{
    needRoom(1);
    words_[count_++] = word;
}

inline void GeometryList::pack(GxCommand command, const uint32_t *parameters, int n)
{
    uint32_t *out = words_ + count_; // not count_ itself: it would be stored and read again at every word
    if (slot_ == 4) // a new group: its command word first
    {
        if (!lastHasParameters_)
            *out++ = 0; // the last group ended on a command without parameters: its dummy parameter
        header_ = int(out - words_);
        *out++ = uint32_t(command);
        slot_ = 1;
    }
    else
        words_[header_] |= uint32_t(command) << (8 * slot_++);
    for (int i = 0; i < n; i++)
        *out++ = parameters[i];
    count_ = int(out - words_);
    lastHasParameters_ = n > 0;
    commands_++;
}

void GeometryList::add(GxCommand command, const uint32_t *parameters)
{
    DL_ASSERT(!finished_, "3D command list: a command after finish() (SWAP_BUFFERS ends the frame's list)");
    const int n = gxParameterCount(command);
    DL_ASSERT(n >= 0 && command != GxCommand::Nop, "3D command list: 0x%02x is not a geometry command", unsigned(command));
    if (command == GxCommand::Begin)
        closePrimitive();
    else if (command == GxCommand::End)
    {
        closePrimitive();
        inPrimitive_ = false;
    }
    else if (isGxVertex(command))
    {
        DL_ASSERT(inPrimitive_, "3D command list: a vertex outside Begin .. End");
        primitiveVertices_++;
        vertices_++;
    }

    needRoom(n + (slot_ == 4 ? (lastHasParameters_ ? 1 : 2) : 0)); // with a new group's command word (and dummy)
    pack(command, parameters, n);
}

namespace {

// pack() for commands that all have parameters, its state in registers: through the members, every word
// written could be one of them as far as the compiler knows, so it stores and reloads them each time.
struct GroupWriter
{
    uint32_t *out;
    uint32_t *header; // the open group's command word, written when the group is full
    uint32_t group;
    int slot;

    DL_HOT_HELPER inline void command(GxCommand c)
    {
        if (slot == 4)
        {
            *header = group;
            header = out++;
            group = 0;
            slot = 0;
        }
        group |= uint32_t(c) << (8 * slot);
        slot++;
    }
};

} // namespace

void GeometryList::colouredQuad(uint16_t rgb, const uint32_t texCoords[4], const uint32_t corners[8],
                                const uint32_t *newAttributes)
{
    DL_ASSERT(!finished_, "3D command list: a command after finish() (SWAP_BUFFERS ends the frame's list)");
    needRoom(COLOURED_QUAD_WORDS);
    if (newAttributes)
    {
        // Closing one quad, the common case: closePrimitive() without its divisions.
        if (inPrimitive_ && primitive_ == GxPrimitive::Quads && primitiveVertices_ == 4)
            polygons_++;
        else
            closePrimitive();
    }
    else
        DL_ASSERT(inPrimitive_, "3D command list: a vertex outside Begin .. End");
    if (slot_ == 4) // open the first group here, so that the writer always has one
    {
        if (!lastHasParameters_)
            words_[count_++] = 0;
        header_ = count_;
        words_[count_++] = 0;
        slot_ = 0;
    }
    GroupWriter w{words_ + count_, words_ + header_, words_[header_], slot_};
    if (newAttributes)
    {
        w.command(GxCommand::PolygonAttributes);
        *w.out++ = *newAttributes;
        w.command(GxCommand::Begin);
        *w.out++ = uint32_t(GxPrimitive::Quads);
        inPrimitive_ = true;
        primitive_ = GxPrimitive::Quads;
        primitiveVertices_ = 0;
        commands_ += 2;
    }
    w.command(GxCommand::Color);
    *w.out++ = rgb & 0x7FFFu;
    for (int k = 0; k < 4; k++)
    {
        w.command(GxCommand::TexCoord);
        *w.out++ = texCoords[k];
        w.command(GxCommand::Vertex16);
        *w.out++ = corners[2 * k];
        *w.out++ = corners[2 * k + 1];
    }
    *w.header = w.group;
    count_ = int(w.out - words_);
    header_ = int(w.header - words_);
    slot_ = w.slot;
    lastHasParameters_ = true;
    commands_ += 9;
    primitiveVertices_ += 4;
    vertices_ += 4;
}

void GeometryList::addMatrix(GxCommand command, const int32_t *words)
{
    add(command, reinterpret_cast<const uint32_t *>(words)); // the same bits
}

void GeometryList::screenView(const GxMatrix4x4 &projection)
{
    DL_ASSERT(viewportWord_ < 0, "3D command list: screenView twice in one list");
    viewport(0, 0, 255, 191);
    viewportWord_ = count_ - 1; // a command's parameters are the last words it pushed
    matrixMode(GxMatrixMode::Projection);
    viewProjection(projection);
}

void GeometryList::viewProjection(const GxMatrix4x4 &projection)
{
    DL_ASSERT(projectionCount_ < MAX_VIEW_PROJECTIONS, "3D command list: more than %d view projections",
              MAX_VIEW_PROJECTIONS);
    matrixLoad(projection);
    projectionWords_[projectionCount_] = count_ - GxMatrix4x4::WORD_COUNT;
    projections_[projectionCount_++] = projection;
}

void GeometryList::drawHalf(ScreenHalf half)
{
    if (viewportWord_ < 0)
        return;
    words_[viewportWord_] = half == ScreenHalf::Left    ? gxViewport(0, 0, 127, 191)
                            : half == ScreenHalf::Right ? gxViewport(128, 0, 255, 191)
                                                        : gxViewport(0, 0, 255, 191);
    // The hardware's row i is the projection's column i (gx_matrix.h): word 4i + 0 feeds clip x, 4i + 3 clip w.
    const int32_t sign = half == ScreenHalf::Left ? 1 : -1;
    for (int p = 0; p < projectionCount_; p++)
        for (int i = 0; i < GxMatrix4x4::WORD_COUNT; i++)
        {
            const int32_t *row = &projections_[p].words[i & ~3];
            const bool xColumn = (i & 3) == 0 && half != ScreenHalf::Whole;
            words_[projectionWords_[p] + i] = uint32_t(xColumn ? 2 * row[0] + sign * row[3] : projections_[p].words[i]);
        }
}

void GeometryList::matrixScale(const Vector3 &s)
{
    const uint32_t p[3] = {uint32_t(s.x.raw()), uint32_t(s.y.raw()), uint32_t(s.z.raw())};
    add(GxCommand::MatrixScale, p);
}

void GeometryList::matrixTranslate(const Vector3 &t)
{
    const uint32_t p[3] = {uint32_t(t.x.raw()), uint32_t(t.y.raw()), uint32_t(t.z.raw())};
    add(GxCommand::MatrixTranslate, p);
}

void GeometryList::begin(GxPrimitive primitive)
{
    add1(GxCommand::Begin, uint32_t(primitive));
    inPrimitive_ = true;
    primitive_ = primitive;
    primitiveVertices_ = 0;
}

void GeometryList::vertex(const Vector3 &v)
{
    DL_ASSERT(gxVertex16Fits(v.x.raw()) && gxVertex16Fits(v.y.raw()) && gxVertex16Fits(v.z.raw()),
              "3D vertex (%d, %d, %d)/4096 outside -8 .. 8: scale the model down and its matrix up", int(v.x.raw()),
              int(v.y.raw()), int(v.z.raw()));
    const uint32_t p[2] = {gxVertex16XY(v.x.raw(), v.y.raw()), gxVertex16Z(v.z.raw())};
    add(GxCommand::Vertex16, p);
}

void GeometryList::prepareBoxTests()
{
    GxPolygonAttributes a;
    a.farPlaneClipped = true;
    a.oneDotShown = true;
    polygonAttributes(a);
    begin(GxPrimitive::Triangles);
    end();
}

void GeometryList::boxTest(int32_t x, int32_t y, int32_t z, int32_t width, int32_t height, int32_t depth)
{
    DL_ASSERT(gxVertex16Fits(x) && gxVertex16Fits(y) && gxVertex16Fits(z) && gxVertex16Fits(x + width) &&
                  gxVertex16Fits(y + height) && gxVertex16Fits(z + depth),
              "3D box test from (%d, %d, %d) by (%d, %d, %d) /4096 leaves -8 .. 8", int(x), int(y), int(z), int(width),
              int(height), int(depth));
    const uint32_t p[3] = {gxBoxTestXY(x, y), gxBoxTestZW(z, width), gxBoxTestHD(height, depth)};
    add(GxCommand::BoxTest, p);
}

void GeometryList::positionTest(const Vector3 &v)
{
    DL_ASSERT(gxVertex16Fits(v.x.raw()) && gxVertex16Fits(v.y.raw()) && gxVertex16Fits(v.z.raw()),
              "3D position test at (%d, %d, %d)/4096 outside -8 .. 8", int(v.x.raw()), int(v.y.raw()), int(v.z.raw()));
    const uint32_t p[2] = {gxVertex16XY(v.x.raw(), v.y.raw()), gxVertex16Z(v.z.raw())};
    add(GxCommand::PositionTest, p);
}

void GeometryList::closeGroupForBlock()
{
    DL_ASSERT(!finished_, "3D command list: a mesh after finish() (SWAP_BUFFERS ends the frame's list)");
    DL_ASSERT(!inPrimitive_, "3D command list: a mesh added between Begin and End");
    if (!lastHasParameters_)
        push(0); // the open group ended on a command without parameters: its dummy parameter
    slot_ = 4; // the next command starts a group of its own
    lastHasParameters_ = true;
}

void GeometryList::callPacked(const uint32_t *words, int count, int polygons, int vertices)
{
    closeGroupForBlock();
    DL_ASSERT(callCount_ < callCapacity_,
              "3D command list: %d meshes drawn this frame, the call table's limit (%d polygons, %d vertices so far); "
              "raise it in Project Settings > Engine limits > 3D meshes per frame",
              callCapacity_, polygons_, vertices_);
    calls_[callCount_++] = GeometryCall{count_, words, count};
    calledWords_ += count;
    polygons_ += polygons;
    vertices_ += vertices;
}

GeometrySegment GeometryList::segment(int index) const
{
    DL_ASSERT(index >= 0 && index < segmentCount(), "GeometryList::segment(%d): there are %d", index, segmentCount());
    const int call = index / 2;
    if (index % 2 == 1)
        return {calls_[call].words, calls_[call].wordCount};
    const int from = call == 0 ? 0 : calls_[call - 1].ownWordsBefore;
    const int to = call < callCount_ ? calls_[call].ownWordsBefore : count_;
    return {words_ + from, to - from};
}

void GeometryList::appendPacked(const uint32_t *words, int count, int polygons, int vertices)
{
    closeGroupForBlock();
    DL_ASSERT(count_ + count <= capacity_,
              "3D command list full: %d words, a mesh of %d more (%d polygons, %d vertices so far); raise it in "
              "Project Settings > Engine limits > 3D command list",
              capacity_, count, polygons_, vertices_);
    for (int i = 0; i < count; i++)
        words_[count_ + i] = words[i];
    count_ += count;
    polygons_ += polygons;
    vertices_ += vertices;
}

void GeometryList::closePrimitive()
{
    if (!inPrimitive_)
        return;
    DL_ASSERT(gxPrimitiveComplete(primitive_, primitiveVertices_),
              "3D command list: %d vertices don't close a primitive of type %d (triangles take 3 each, quads 4, "
              "strips 3+ / 4+ even); the 3D hardware would lock up",
              primitiveVertices_, int(primitive_));
    polygons_ += gxPolygons(primitive_, primitiveVertices_);
    primitiveVertices_ = 0;
}

void GeometryList::finish(const GxSwap &swap)
{
    closePrimitive();
    inPrimitive_ = false;
    add1(GxCommand::SwapBuffers, gxSwap(swap));
    finished_ = true;
}
