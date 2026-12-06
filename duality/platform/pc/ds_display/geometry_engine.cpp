#include "duality/platform/pc/ds_display/geometry_engine.h"

namespace {

constexpr int32_t ONE = 4096; // 1.0 in 20.12

GxMatrix4x4 identity()
{
    GxMatrix4x4 m;
    m.words[0] = m.words[5] = m.words[10] = m.words[15] = ONE;
    return m;
}

// A sum of products, shifted right by `shift` (arithmetic: toward minus infinity), wrapped to
// 32 bits like the hardware's registers.
int32_t narrow(__int128 sum, int shift) { return int32_t(int64_t(sum >> shift)); }

// C = M * C (GBATEK: "Sets C=M*C"), both in the row-vector layout.
void multiplyInto(GxMatrix4x4 &c, const GxMatrix4x4 &m)
{
    GxMatrix4x4 r;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
        {
            __int128 sum = 0;
            for (int k = 0; k < 4; k++)
                sum += int64_t(m.words[i * 4 + k]) * c.words[k * 4 + j];
            r.words[i * 4 + j] = narrow(sum, 12);
        }
    c = r;
}

void loadInto(GxMatrix4x4 &c, const GxMatrix4x4 &m) { c = m; }

int32_t signExtend(uint32_t value, int bits)
{
    const uint32_t sign = 1u << (bits - 1), mask = (sign << 1) - 1;
    return int32_t((value & mask) ^ sign) - int32_t(sign);
}

int16_t wrap16(int64_t v) { return int16_t(uint16_t(uint64_t(v) & 0xFFFFu)); }

// (x, y, z, 1) * M: a point through a matrix (vertices, POS_TEST, the box test's corners).
GxClipVertex transform(int32_t x, int32_t y, int32_t z, const GxMatrix4x4 &m)
{
    int32_t out[4];
    for (int j = 0; j < 4; j++)
        out[j] = narrow(__int128(int64_t(x) * m.words[j]) + int64_t(y) * m.words[4 + j] + int64_t(z) * m.words[8 + j] +
                            int64_t(ONE) * m.words[12 + j],
                        12);
    GxClipVertex v;
    v.x = out[0];
    v.y = out[1];
    v.z = out[2];
    v.w = out[3];
    return v;
}

// (x, y, z, 0) * M's upper 3x3, for directions in 20.12 (normals, light vectors, VEC_TEST).
void direction(const int32_t in[3], const GxMatrix4x4 &m, int32_t out[3])
{
    for (int j = 0; j < 3; j++)
        out[j] = narrow(__int128(int64_t(in[0]) * m.words[j]) + int64_t(in[1]) * m.words[4 + j] +
                            int64_t(in[2]) * m.words[8 + j],
                        12);
}

// A 1.0.9 vector parameter (NORMAL, LIGHT_VECTOR, VEC_TEST), widened to 12 fraction bits.
void unpackDirection(uint32_t p, int32_t out[3])
{
    for (int i = 0; i < 3; i++)
        out[i] = signExtend(p >> (10 * i), 10) * 8;
}

int64_t dot(const int32_t a[3], const int32_t b[3])
{
    return int64_t(a[0]) * b[0] + int64_t(a[1]) * b[1] + int64_t(a[2]) * b[2];
}

// COLOR's 5 -> 6 bits (GBATEK): zero stays zero, others become x * 2 + 1.
uint8_t expand(int c) { return uint8_t(c == 0 ? 0 : c * 2 + 1); }

void unpackRgb(uint32_t p, uint8_t out[3])
{
    out[0] = uint8_t(p & 31);
    out[1] = uint8_t((p >> 5) & 31);
    out[2] = uint8_t((p >> 10) & 31);
}

// The sign of the polygon's turn in clip space: det | x y w | of three vertices.
__int128 facing(const GxClipVertex &a, const GxClipVertex &b, const GxClipVertex &c)
{
    auto minor = [](int32_t p, int32_t q, int32_t r, int32_t s) { return __int128(int64_t(p) * s) - int64_t(q) * r; };
    return __int128(a.x) * minor(b.y, b.w, c.y, c.w) - __int128(a.y) * minor(b.x, b.w, c.x, c.w) +
           __int128(a.w) * minor(b.x, b.y, c.x, c.y);
}

} // namespace

void GeometryEngine::reset()
{
    mode_ = 0;
    projection_ = position_ = vector_ = texture_ = clip_ = identity();
    projectionStack_ = textureStack_ = identity();
    for (int i = 0; i < 32; i++)
        positionStack_[i] = vectorStack_[i] = identity();
    projectionPointer_ = texturePointer_ = positionPointer_ = 0;
    stackError_ = false;
    last_[0] = last_[1] = last_[2] = 0;
    color_[0] = color_[1] = color_[2] = expand(31);
    rawTexCoord_[0] = rawTexCoord_[1] = texCoord_[0] = texCoord_[1] = 0;
    pendingAttributes_ = attributes_ = textureImage_ = paletteBase_ = 0;
    for (int c = 0; c < 3; c++)
        diffuse_[c] = ambient_[c] = specular_[c] = emission_[c] = 0;
    shininessTable_ = false;
    for (uint8_t &s : shininess_)
        s = 0;
    for (Light &l : lights_)
        l = Light{};
    viewport_[0] = 0;
    viewport_[1] = 0;
    viewport_[2] = 255;
    viewport_[3] = 191;
    oneDotDepth_ = 0x7FFF;
    inPrimitive_ = false;
    pending_ = stripIndex_ = 0;
    boxResult_ = false;
    for (int32_t &r : positionResult_)
        r = 0;
    for (int16_t &r : vectorResult_)
        r = 0;
    lists_[0].clear();
    lists_[1].clear();
    shown_ = 0;
}

void GeometryEngine::acknowledgeStackError()
{
    stackError_ = false;
    projectionPointer_ = 0; // GBATEK: also resets the projection stack pointer
    texturePointer_ = 0;    // ("probably" the texture one too)
}

// --- The list ------------------------------------------------------------------------------

void GeometryEngine::run(const uint32_t *words, int count)
{
    int i = 0;
    while (i < count)
    {
        const uint32_t header = words[i++];
        bool lastWithoutParameters = false;
        for (int slot = 0; slot < 4; slot++)
        {
            const uint32_t code = (header >> (8 * slot)) & 0xFF;
            if (code == 0) // NOP: padding
                continue;
            int n = gxParameterCount(GxCommand(code));
            if (n < 0) // not a command: ignored, no parameters
                n = 0;
            if (i + n > count) // a list cut short: what's there is all the hardware would get
                return;
            execute(GxCommand(code), words + i);
            i += n;
            lastWithoutParameters = n == 0;
        }
        // A group ending on a command without parameters is followed by a dummy parameter
        // (geometry_list.h).
        if (lastWithoutParameters && i < count)
            i++;
    }
}

void GeometryEngine::run(const GeometryList &list)
{
    for (int i = 0; i < list.segmentCount(); i++)
    {
        const GeometrySegment s = list.segment(i);
        source_ = i % 2 ? uint16_t((i - 1) / 2) : GX_NO_SOURCE; // odd segments are calls
        run(s.words, s.wordCount); // each segment is whole groups: run() keeps nothing between calls
    }
    source_ = GX_NO_SOURCE;
}

void GeometryEngine::execute(GxCommand command, const uint32_t *p)
{
    switch (command)
    {
    case GxCommand::MatrixMode:
        mode_ = int(p[0] & 3);
        break;
    case GxCommand::MatrixPush:
        push();
        break;
    case GxCommand::MatrixPop:
        pop(signExtend(p[0], 6));
        break;
    case GxCommand::MatrixStore:
        store(int(p[0] & 31));
        break;
    case GxCommand::MatrixRestore:
        restore(int(p[0] & 31));
        break;
    case GxCommand::MatrixIdentity:
        apply(loadInto, identity(), true);
        break;
    case GxCommand::MatrixLoad4x4:
    case GxCommand::MatrixMultiply4x4:
    {
        GxMatrix4x4 m;
        for (int k = 0; k < 16; k++)
            m.words[k] = int32_t(p[k]);
        apply(command == GxCommand::MatrixLoad4x4 ? loadInto : multiplyInto, m, true);
        break;
    }
    case GxCommand::MatrixLoad4x3:
    case GxCommand::MatrixMultiply4x3:
    {
        GxMatrix4x4 m; // rows of three, the fourth column 0 0 0 1
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 3; c++)
                m.words[r * 4 + c] = int32_t(p[r * 3 + c]);
        m.words[15] = ONE;
        apply(command == GxCommand::MatrixLoad4x3 ? loadInto : multiplyInto, m, true);
        break;
    }
    case GxCommand::MatrixMultiply3x3:
    {
        GxMatrix4x4 m = identity();
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++)
                m.words[r * 4 + c] = int32_t(p[r * 3 + c]);
        apply(multiplyInto, m, true);
        break;
    }
    case GxCommand::MatrixScale:
    {
        GxMatrix4x4 m = identity();
        for (int k = 0; k < 3; k++)
            m.words[k * 5] = int32_t(p[k]);
        apply(multiplyInto, m, false); // mode 2: the position matrix only (keeps light vectors' length)
        break;
    }
    case GxCommand::MatrixTranslate:
    {
        GxMatrix4x4 m = identity();
        for (int k = 0; k < 3; k++)
            m.words[12 + k] = int32_t(p[k]);
        apply(multiplyInto, m, true);
        break;
    }
    case GxCommand::Color:
    {
        uint8_t rgb[3];
        unpackRgb(p[0], rgb);
        for (int c = 0; c < 3; c++)
            color_[c] = expand(rgb[c]);
        break;
    }
    case GxCommand::Normal:
        normal(p[0]);
        break;
    case GxCommand::TexCoord:
        texCoord(p[0]);
        break;
    case GxCommand::Vertex16:
        vertex(int16_t(p[0] & 0xFFFF), int16_t(p[0] >> 16), int16_t(p[1] & 0xFFFF));
        break;
    case GxCommand::Vertex10:
        vertex(int16_t(signExtend(p[0], 10) * 64), int16_t(signExtend(p[0] >> 10, 10) * 64),
               int16_t(signExtend(p[0] >> 20, 10) * 64));
        break;
    case GxCommand::VertexXY:
        vertex(int16_t(p[0] & 0xFFFF), int16_t(p[0] >> 16), last_[2]);
        break;
    case GxCommand::VertexXZ:
        vertex(int16_t(p[0] & 0xFFFF), last_[1], int16_t(p[0] >> 16));
        break;
    case GxCommand::VertexYZ:
        vertex(last_[0], int16_t(p[0] & 0xFFFF), int16_t(p[0] >> 16));
        break;
    case GxCommand::VertexDiff:
        vertex(wrap16(last_[0] + signExtend(p[0], 10)), wrap16(last_[1] + signExtend(p[0] >> 10, 10)),
               wrap16(last_[2] + signExtend(p[0] >> 20, 10)));
        break;
    case GxCommand::PolygonAttributes:
        pendingAttributes_ = p[0];
        break;
    case GxCommand::TextureImage:
        textureImage_ = p[0];
        break;
    case GxCommand::PaletteBase:
        paletteBase_ = p[0] & 0x1FFF;
        break;
    case GxCommand::DiffuseAmbient:
        unpackRgb(p[0], diffuse_);
        unpackRgb(p[0] >> 16, ambient_);
        if (p[0] & 0x8000) // "set vertex color": the diffuse colour, as COLOR would
            for (int c = 0; c < 3; c++)
                color_[c] = expand(diffuse_[c]);
        break;
    case GxCommand::SpecularEmission:
        unpackRgb(p[0], specular_);
        unpackRgb(p[0] >> 16, emission_);
        shininessTable_ = (p[0] & 0x8000) != 0;
        break;
    case GxCommand::LightVector:
        lightVector(p[0]);
        break;
    case GxCommand::LightColor:
        unpackRgb(p[0], lights_[p[0] >> 30].color);
        break;
    case GxCommand::Shininess:
        for (int k = 0; k < 128; k++)
            shininess_[k] = uint8_t(p[k / 4] >> (8 * (k % 4)));
        break;
    case GxCommand::Begin:
        begin(GxPrimitive(p[0] & 3));
        break;
    case GxCommand::End: // does nothing on the hardware
        break;
    case GxCommand::SwapBuffers:
        swapBuffers(p[0]);
        break;
    case GxCommand::Viewport:
        for (int k = 0; k < 4; k++)
            viewport_[k] = int((p[0] >> (8 * k)) & 0xFF);
        break;
    case GxCommand::BoxTest:
        boxTest(p);
        break;
    case GxCommand::PositionTest:
    {
        last_[0] = int16_t(p[0] & 0xFFFF); // "POS_TEST overwrites the internal VTX registers"
        last_[1] = int16_t(p[0] >> 16);
        last_[2] = int16_t(p[1] & 0xFFFF);
        const GxClipVertex v = transform(last_[0], last_[1], last_[2], clip_);
        positionResult_[0] = v.x;
        positionResult_[1] = v.y;
        positionResult_[2] = v.z;
        positionResult_[3] = v.w;
        break;
    }
    case GxCommand::VectorTest:
    {
        int32_t in[3], out[3];
        unpackDirection(p[0], in);
        direction(in, vector_, out);
        for (int k = 0; k < 3; k++) // 4 sign bits and 12 fraction bits: +1.0 reads as -1.0
            vectorResult_[k] = int16_t(signExtend(uint32_t(out[k]), 13));
        break;
    }
    case GxCommand::Nop:
        break;
    }
}

// --- Matrices --------------------------------------------------------------------------------

GxMatrix4x4 &GeometryEngine::current()
{
    switch (mode_)
    {
    case 0: return projection_;
    case 3: return texture_;
    default: return position_;
    }
}

void GeometryEngine::changed()
{
    if (mode_ == 3)
        return;
    // ClipMatrix = PositionMatrix * ProjectionMatrix (row vectors: a vertex meets the position
    // matrix first). multiplyInto(C, M) computes M * C, so C is the projection.
    GxMatrix4x4 c = projection_;
    multiplyInto(c, position_);
    clip_ = c;
}

void GeometryEngine::apply(void (*operation)(GxMatrix4x4 &, const GxMatrix4x4 &), const GxMatrix4x4 &m,
                           bool vectorToo)
{
    operation(current(), m);
    if (mode_ == 2 && vectorToo)
        operation(vector_, m);
    changed();
}

// The stacks (GBATEK, "DS 3D Matrix Stack"). Modes 1 and 2 both move the position and the
// vector stack together; the projection and texture stacks hold one matrix, their 1-bit pointer
// reaching 1 is the error; the position stack's slots 31..63 (mirrors of 0..31) are.
void GeometryEngine::push()
{
    if (mode_ == 0 || mode_ == 3)
    {
        int &pointer = mode_ == 0 ? projectionPointer_ : texturePointer_;
        if (pointer == 1)
            stackError_ = true;
        (mode_ == 0 ? projectionStack_ : textureStack_) = current();
        pointer = (pointer + 1) & 1;
        return;
    }
    if (positionPointer_ >= 31)
        stackError_ = true;
    positionStack_[positionPointer_ & 31] = position_;
    vectorStack_[positionPointer_ & 31] = vector_;
    positionPointer_ = (positionPointer_ + 1) & 63;
}

void GeometryEngine::pop(int count)
{
    if (mode_ == 0 || mode_ == 3) // the parameter is ignored: one
    {
        int &pointer = mode_ == 0 ? projectionPointer_ : texturePointer_;
        pointer = (pointer - 1) & 1;
        if (pointer == 1)
            stackError_ = true;
        current() = mode_ == 0 ? projectionStack_ : textureStack_;
        changed();
        return;
    }
    positionPointer_ = (positionPointer_ - count) & 63;
    if (positionPointer_ >= 31)
        stackError_ = true;
    position_ = positionStack_[positionPointer_ & 31];
    vector_ = vectorStack_[positionPointer_ & 31];
    changed();
}

void GeometryEngine::store(int slot)
{
    if (mode_ == 0 || mode_ == 3) // the slot is ignored
    {
        (mode_ == 0 ? projectionStack_ : textureStack_) = current();
        return;
    }
    if (slot == 31)
        stackError_ = true;
    positionStack_[slot] = position_;
    vectorStack_[slot] = vector_;
}

void GeometryEngine::restore(int slot)
{
    if (mode_ == 0 || mode_ == 3)
    {
        current() = mode_ == 0 ? projectionStack_ : textureStack_;
        changed();
        return;
    }
    if (slot == 31)
        stackError_ = true;
    position_ = positionStack_[slot];
    vector_ = vectorStack_[slot];
    changed();
}

// --- Vertex attributes -------------------------------------------------------------------

void GeometryEngine::texCoord(uint32_t p)
{
    rawTexCoord_[0] = int16_t(p & 0xFFFF);
    rawTexCoord_[1] = int16_t(p >> 16);
    if (textureMode() == 1) // (S T 1/16 1/16) * M: 1/16 is 1 in 1.11.4
    {
        const int32_t *m = texture_.words;
        for (int k = 0; k < 2; k++)
            texCoord_[k] = wrap16(narrow(__int128(int64_t(rawTexCoord_[0]) * m[k]) + int64_t(rawTexCoord_[1]) * m[4 + k] +
                                             m[8 + k] + m[12 + k],
                                         12));
    }
    else // mode 0 as given; modes 2 and 3 recompute at NORMAL / each vertex
    {
        texCoord_[0] = rawTexCoord_[0];
        texCoord_[1] = rawTexCoord_[1];
    }
}

void GeometryEngine::normal(uint32_t p)
{
    if (textureMode() == 2) // (Nx Ny Nz 1) * M with the bottom row S T: 9 + 12 fraction bits -> 4
    {
        const int32_t *m = texture_.words;
        int32_t n[3];
        for (int i = 0; i < 3; i++)
            n[i] = signExtend(p >> (10 * i), 10);
        for (int k = 0; k < 2; k++)
            texCoord_[k] = wrap16(
                int64_t(narrow(__int128(int64_t(n[0]) * m[k]) + int64_t(n[1]) * m[4 + k] + int64_t(n[2]) * m[8 + k], 17)) +
                rawTexCoord_[k]);
    }

    int32_t raw[3], n[3];
    unpackDirection(p, raw);
    direction(raw, vector_, n);

    int64_t c[3] = {emission_[0], emission_[1], emission_[2]};
    for (int i = 0; i < 4; i++)
    {
        if (!((attributes_ >> i) & 1))
            continue;
        const Light &l = lights_[i];
        int64_t diffuseLevel = -dot(l.direction, n) >> 12;
        if (diffuseLevel < 0)
            diffuseLevel = 0;
        int64_t halfLevel = -dot(l.half, n) >> 12;
        if (halfLevel < 0)
            halfLevel = 0;
        int64_t shine = (halfLevel * halfLevel) >> 12;
        if (shininessTable_)
        {
            const int64_t index = shine >> 5 > 127 ? 127 : shine >> 5;
            shine = int64_t(shininess_[index]) << 4; // 0.8 -> 20.12
        }
        for (int k = 0; k < 3; k++)
        {
            c[k] += (int64_t(specular_[k]) * l.color[k] * shine) >> 17;
            c[k] += (int64_t(diffuse_[k]) * l.color[k] * diffuseLevel) >> 17;
            c[k] += (int64_t(ambient_[k]) * l.color[k]) >> 5;
        }
    }
    for (int k = 0; k < 3; k++)
        color_[k] = expand(int(c[k] > 31 ? 31 : c[k]));
}

void GeometryEngine::lightVector(uint32_t p)
{
    Light &l = lights_[p >> 30];
    int32_t raw[3];
    unpackDirection(p, raw);
    direction(raw, vector_, l.direction);
    // The half vector between the light and the line of sight (0, 0, -1).
    l.half[0] = l.direction[0] >> 1;
    l.half[1] = l.direction[1] >> 1;
    l.half[2] = (l.direction[2] - ONE) >> 1;
}

// --- Vertices and polygons ---------------------------------------------------------------

void GeometryEngine::begin(GxPrimitive primitive)
{
    attributes_ = pendingAttributes_; // POLYGON_ATTR takes effect here
    inPrimitive_ = true;
    primitive_ = primitive;
    pending_ = 0;
    stripIndex_ = 0;
}

void GeometryEngine::vertex(int16_t x, int16_t y, int16_t z)
{
    last_[0] = x;
    last_[1] = y;
    last_[2] = z;
    if (textureMode() == 3) // (Vx Vy Vz 1) * M with the bottom row S T: 12 + 12 fraction bits -> 4
    {
        const int32_t *m = texture_.words;
        for (int k = 0; k < 2; k++)
            texCoord_[k] = wrap16(
                int64_t(narrow(__int128(int64_t(x) * m[k]) + int64_t(y) * m[4 + k] + int64_t(z) * m[8 + k], 20)) +
                rawTexCoord_[k]);
    }
    if (!inPrimitive_) // a vertex outside BEGIN_VTXS makes nothing
        return;

    PrimitiveVertex &pv = primitiveVertices_[pending_++];
    pv.v = transform(x, y, z, clip_);
    pv.v.r = color_[0];
    pv.v.g = color_[1];
    pv.v.b = color_[2];
    pv.v.s = texCoord_[0];
    pv.v.t = texCoord_[1];
    pv.ram = -1;

    PrimitiveVertex *v = primitiveVertices_;
    switch (primitive_)
    {
    case GxPrimitive::Triangles:
        if (pending_ == 3)
        {
            PrimitiveVertex *order[3] = {&v[0], &v[1], &v[2]};
            polygon(order, 3, false);
            pending_ = 0;
        }
        break;
    case GxPrimitive::Quads:
        if (pending_ == 4)
        {
            PrimitiveVertex *order[4] = {&v[0], &v[1], &v[2], &v[3]};
            polygon(order, 4, false);
            pending_ = 0;
        }
        break;
    case GxPrimitive::TriangleStrip:
        if (pending_ == 3)
        {
            PrimitiveVertex *even[3] = {&v[0], &v[1], &v[2]}, *odd[3] = {&v[1], &v[0], &v[2]};
            polygon(stripIndex_ % 2 == 0 ? even : odd, 3, true);
            stripIndex_++;
            v[0] = v[1];
            v[1] = v[2];
            pending_ = 2;
        }
        break;
    case GxPrimitive::QuadStrip:
        if (pending_ == 4)
        {
            PrimitiveVertex *order[4] = {&v[0], &v[1], &v[3], &v[2]};
            polygon(order, 4, true);
            stripIndex_++;
            v[0] = v[2];
            v[1] = v[3];
            pending_ = 2;
        }
        break;
    }
}

void GeometryEngine::polygon(PrimitiveVertex *const *vertices, int count, bool shareable)
{
    PolygonList &list = lists_[1 - shown_];
    auto forget = [&] {
        for (int i = 0; i < count; i++)
            vertices[i]->ram = -1;
    };
    GxClipVertex in[4];
    for (int i = 0; i < count; i++)
        in[i] = vertices[i]->v;

    // Culling, before clipping.
    __int128 turn = facing(in[0], in[1], in[2]);
    if (turn == 0 && count == 4)
        turn = facing(in[0], in[2], in[3]);
    const uint32_t a = attributes_;
    const bool drawBack = (a >> 6) & 1, drawFront = (a >> 7) & 1;
    if ((turn > 0 && !drawFront) || (turn < 0 && !drawBack))
    {
        forget();
        return;
    }
    if (!((a >> 12) & 1) && polygon_clipper::crossesFarPlane(in, count)) // hidden whole
    {
        forget();
        return;
    }

    GxClipVertex clipped[polygon_clipper::MAX_VERTICES];
    const bool cut = !polygon_clipper::inside(in, count);
    const int n = cut ? polygon_clipper::clip(in, count, clipped) : count;
    if (n == 0) // wholly outside
    {
        forget();
        return;
    }
    const GxClipVertex *source = cut ? clipped : in;
    GxScreenVertex screen[polygon_clipper::MAX_VERTICES];
    for (int i = 0; i < n; i++)
        screen[i] = toScreen(source[i]);

    if (!((a >> 13) & 1)) // a 1-dot polygon behind DISP_1DOT_DEPTH is hidden
    {
        bool dot = true, far = true;
        for (int i = 0; i < n; i++)
        {
            dot = dot && screen[i].x == screen[0].x && screen[i].y == screen[0].y;
            far = far && (screen[i].w >> 9) > oneDotDepth_;
        }
        if (dot && far)
        {
            forget();
            return;
        }
    }

    int newVertices = n;
    if (!cut)
        for (int i = 0; i < n; i++)
            if (vertices[i]->ram >= 0)
                newVertices--;
    if (list.polygonCount >= GX_MAX_POLYGONS || list.vertexCount + newVertices > GX_MAX_VERTICES)
    {
        list.overflow = true;
        forget();
        return;
    }

    GxScreenPolygon &polygon = list.polygons[list.polygonCount++];
    for (int i = 0; i < n; i++)
    {
        int index = !cut ? vertices[i]->ram : -1;
        if (index < 0)
        {
            index = list.vertexCount++;
            list.vertices[index] = screen[i];
        }
        polygon.vertices[i] = uint16_t(index);
    }
    polygon.vertexCount = uint8_t(n);
    polygon.front = turn >= 0;
    polygon.attributes = a;
    polygon.textureImage = textureImage_;
    polygon.paletteBase = paletteBase_;
    polygon.source = source_;

    // A clipped strip polygon becomes a separate one (GBATEK): its neighbour shares nothing.
    for (int i = 0; i < count; i++)
        vertices[i]->ram = shareable && !cut ? polygon.vertices[i] : -1;
}

GxScreenVertex GeometryEngine::toScreen(const GxClipVertex &v) const
{
    const int64_t w = v.w > 0 ? v.w : 1; // inside the volume w >= |x|, |y|, |z|; 0 only at a point
    const int64_t width = viewport_[2] - viewport_[0] + 1, height = viewport_[3] - viewport_[1] + 1;
    GxScreenVertex s;
    // GBATEK's formula, stretched from 256 x 192 to the screen size (the same at 256 x 192: the
    // viewport's corner is a whole pixel).
    s.x = int32_t((int64_t(viewport_[0]) * 2 * w + (int64_t(v.x) + w) * width) * screenWidth_ / (2 * w * SCREEN_WIDTH));
    s.y = int32_t(screenHeight_ -
                  (int64_t(viewport_[1]) * 2 * w + (int64_t(v.y) + w) * height) * screenHeight_ / (2 * w * SCREEN_HEIGHT));
    int64_t depth = ((int64_t(v.z) * 0x4000) / w + 0x3FFF) * 0x200;
    s.depth = uint32_t(depth < 0 ? 0 : depth > 0xFFFFFF ? 0xFFFFFF : depth);
    s.w = v.w;
    s.r = uint8_t(v.r);
    s.g = uint8_t(v.g);
    s.b = uint8_t(v.b);
    s.s = int16_t(v.s);
    s.t = int16_t(v.t);
    return s;
}

GxTestResults GeometryEngine::runTests(const uint32_t *words, int count)
{
    run(words, count);
    GxTestResults r;
    r.ran = true;
    r.boxInside = boxResult_;
    for (int i = 0; i < 4; i++)
        r.position[i] = positionResult_[i];
    for (int i = 0; i < 3; i++)
        r.vector[i] = vectorResult_[i];
    return r;
}

void GeometryEngine::boxTest(const uint32_t *p)
{
    const int32_t x = int16_t(p[0] & 0xFFFF), y = int16_t(p[0] >> 16), z = int16_t(p[1] & 0xFFFF);
    const int32_t width = int16_t(p[1] >> 16), height = int16_t(p[2] & 0xFFFF), depth = int16_t(p[2] >> 16);
    GxClipVertex corner[8]; // index bits: x | y << 1 | z << 2
    for (int i = 0; i < 8; i++)
        corner[i] = transform(x + (i & 1 ? width : 0), y + (i & 2 ? height : 0), z + (i & 4 ? depth : 0), clip_);
    boxResult_ = false;
    for (const GxClipVertex &c : corner)
        if (polygon_clipper::inside(&c, 1))
        {
            boxResult_ = true;
            return;
        }
    static constexpr int FACES[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4},
                                        {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};
    for (const auto &face : FACES)
    {
        const GxClipVertex quad[4] = {corner[face[0]], corner[face[1]], corner[face[2]], corner[face[3]]};
        GxClipVertex out[polygon_clipper::MAX_VERTICES];
        if (polygon_clipper::clip(quad, 4, out) > 0)
        {
            boxResult_ = true;
            return;
        }
    }
}

void GeometryEngine::swapBuffers(uint32_t p)
{
    PolygonList &built = lists_[1 - shown_];
    built.swap.manualSort = (p & 1) != 0;
    built.swap.wBuffer = (p & 2) != 0;
    shown_ = 1 - shown_;
    lists_[1 - shown_].clear();
    pending_ = 0; // a strip doesn't carry over into the next frame
    stripIndex_ = 0;
}
