// GeometryList: one frame's geometry commands for the 3D engine, packed as the hardware reads
// them (docs/3d.html, section 4b), built by the CPU and sent whole: the DS feeds it to the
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
// Memory: the words are the caller's (the stage's buffer, DL_GEOMETRY_WORDS; a test's array).
// A full list panics with the counts. clear() starts the next frame's; finish() ends one with
// SWAP_BUFFERS, after which nothing more may be added.
//
// The counters (polygons, vertices) are as submitted: before the hardware culls back faces
// and clips to the view, so an upper bound on the 2048 polygons and 6144 vertices a frame may
// hold. A primitive left unclosed (5 vertices of triangles) panics at the next Begin or at
// finish(): swapping with one would lock the 3D hardware until power-off.
//
// The typed methods are the commands of platform/gx_command.h by GBATEK's names; add() takes
// any command and its raw parameter words.

#pragma once

#include "duality/core/math/gx_matrix.h"
#include "duality/core/math/vector3.h"
#include "duality/platform/gx_command.h"

#include <cstdint>

constexpr int GX_MAX_POLYGONS = 2048; // a frame's polygon RAM
constexpr int GX_MAX_VERTICES = 6144; // a frame's vertex RAM

class GeometryList
{
public:
    GeometryList(uint32_t *words, int capacity) : words_(words), capacity_(capacity) {}
    GeometryList(const GeometryList &) = delete;
    GeometryList &operator=(const GeometryList &) = delete;

    void clear();

    // Any command, with gxParameterCount(command) words from `parameters`.
    void add(GxCommand command, const uint32_t *parameters = nullptr);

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
    // Room left, in words (a frame's list has DL_GEOMETRY_WORDS).
    int wordsLeft() const { return capacity_ - count_; }

    // --- Polygon state ---
    void polygonAttributes(const GxPolygonAttributes &a) { add1(GxCommand::PolygonAttributes, gxPolygonAttributes(a)); }
    void textureImage(uint32_t encoded) { add1(GxCommand::TextureImage, encoded); } // gxTextureImage()
    void paletteBase(uint32_t encoded) { add1(GxCommand::PaletteBase, encoded); }   // gxPaletteBase()
    void viewport(int x1, int y1, int x2, int y2) { add1(GxCommand::Viewport, gxViewport(x1, y1, x2, y2)); }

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

    // Ends the frame's list: SWAP_BUFFERS. Panics if a primitive is unclosed.
    void finish(const GxSwap &swap);

    // --- Reading ---
    const uint32_t *words() const { return words_; }
    int wordCount() const { return count_; }
    int capacity() const { return capacity_; }
    bool empty() const { return count_ == 0; }
    bool finished() const { return finished_; }
    int polygons() const { return polygons_ + gxPolygons(primitive_, primitiveVertices_); }
    int vertices() const { return vertices_; }
    int commands() const { return commands_; }

private:
    void add1(GxCommand command, uint32_t parameter) { add(command, &parameter); }
    void addMatrix(GxCommand command, const int32_t *words);
    void push(uint32_t word);
    void closePrimitive(); // counts it, checks it was complete

    uint32_t *words_;
    int capacity_;
    int count_ = 0;
    int header_ = -1;      // the open group's command word, or -1
    int slot_ = 4;         // commands in the open group (4: none open)
    bool lastHasParameters_ = true;
    bool finished_ = false;
    bool inPrimitive_ = false;
    GxPrimitive primitive_ = GxPrimitive::Triangles;
    int primitiveVertices_ = 0;
    int polygons_ = 0, vertices_ = 0, commands_ = 0;
};
