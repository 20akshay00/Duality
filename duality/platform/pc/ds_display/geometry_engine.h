// GeometryEngine: the PC host's model of the DS geometry engine (docs/learning/3d.html, section 5d).
// It reads the same packed command list the DS sends to its FIFO (platform/three_d/geometry_list.h)
// and does what the hardware does with it, in the hardware's fixed point: the matrix modes and
// stacks, vertices through the clip matrix, lighting at NORMAL, the texture-coordinate modes,
// primitives assembled into polygons, back faces culled, polygons clipped to the view volume,
// the viewport, and vertex / polygon RAM filled up to its limits. SWAP_BUFFERS hands the frame's
// PolygonList (polygon_list.h) over to the renderer (3D-6). PC only, SDL-free (the tests compile
// it).
//
// State persists across frames, as on the DS (matrices, stacks, material, lights); only the
// polygon and vertex RAM start empty after each swap.
//
// Written from GBATEK. Where GBATEK is silent we chose, and say so here (docs/3d-plan.md, "Made
// in 3D-5"). Small differences from the DS are accepted: those a melonDS comparison finds are
// noted in docs/learning/3d.html, section 5d ("Known differences"), not chased:
//   - matrix products: 64-bit sums of the products, then an arithmetic shift right by 12
//     (truncation toward minus infinity); vertices likewise; the clip matrix is recomputed at
//     once whenever the position or projection matrix changes;
//   - facing: the sign of the 3x3 determinant of the first three vertices' (x, y, w) in clip
//     space (positive = anticlockwise on screen = front; a quad whose first three are in a line
//     uses 0, 2, 3); zero area is drawn whichever faces are enabled (GBATEK: line segments
//     "are rendered always");
//   - strip order: triangle strip polygon k = v[k], v[k+1], v[k+2] (odd k clockwise, stored
//     as v[k+1], v[k], v[k+2]); quad strip polygon k = v[2k], v[2k+1], v[2k+3], v[2k+2];
//   - vertex RAM: a strip polygon stored unclipped right after its neighbour (also unclipped)
//     stores only its new vertices (1 per triangle, 2 per quad); every other stored polygon
//     stores all of its (clipped) vertices; culled, hidden and wholly outside polygons store
//     nothing and break the sharing;
//   - viewport: x = x1 + (x + w) * (x2 - x1 + 1) / 2w, y = 192 - (y1 + (y + w) * (y2 - y1 + 1) / 2w)
//     (GBATEK's formula; width and height counted inclusively, which puts the far edges one
//     past the last pixel, as GBATEK notes vertices do);
//   - depth: ((z * 0x4000 / w) + 0x3FFF) * 0x200, clamped to 24 bits; w kept as is;
//   - lighting: vectors widened to 12 fraction bits, dot products in 20.12, each light term a
//     product of 5-bit colours and a 12-bit level shifted right by 17 (ambient by 5), summed,
//     clamped to 31, then expanded to 6 bits like COLOR; shininess = level^2, the table index
//     its top 7 bits;
//   - texture coordinates: one shift to 4 fraction bits after the sums (mode 1: >> 12, mode 2:
//     >> 17, mode 3: >> 20), masked to 16 bits; mode 2 uses the normal before the directional
//     matrix (GBATEK's pseudocode order);
//   - box test: the six faces clipped to the view volume; true if any part is left.
//
// Tooling beyond the DS (the editor's 3D view, 3D-12): setScreenSize renders a larger picture,
// the viewport's 256 x 192 stretched over it (at 256 x 192 the formula above, exactly); each
// polygon carries the call it came from (GxScreenPolygon::source), so a picture's pixels can be
// traced back to meshes.

#pragma once

#include "duality/core/math/linalg/gx_matrix.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/pc/ds_display/polygon_clipper.h"
#include "duality/platform/pc/ds_display/polygon_list.h"

#include <cstdint>
#include <vector>

class GeometryEngine
{
public:
    GeometryEngine() { reset(); }

    // Power-on: identity matrices, empty stacks, white vertex colour, whole-screen viewport.
    void reset();

    // The picture the viewport maps onto (default the DS's 256 x 192; the editor's view is larger).
    static constexpr int SCREEN_WIDTH = 256, SCREEN_HEIGHT = 192;
    void setScreenSize(int width, int height)
    {
        screenWidth_ = width;
        screenHeight_ = height;
    }

    // Runs a packed list (GeometryList's words). A SWAP_BUFFERS in it ends the frame: its polygons
    // become polygons() and the RAM starts empty for the next.
    void run(const uint32_t *words, int count);
    // A whole list as the DS sends it: its segments in order, the called meshes from where they are
    // (geometry_list.h).
    void run(const GeometryList &list);
    // One command with its gxParameterCount() parameter words (codes that aren't commands are
    // ignored, as the hardware does).
    void execute(GxCommand command, const uint32_t *parameters = nullptr);

    // The last swapped frame's polygons, and the one being built.
    const PolygonList &polygons() const { return lists_[shown_]; }
    const PolygonList &building() const { return lists_[1 - shown_]; }

    // DISP_1DOT_DEPTH (a register outside the list): polygons of one dot whose vertices all lie
    // further than this w (12.3) are hidden when their POLYGON_ATTR asks for it.
    void setOneDotDepth(uint16_t w) { oneDotDepth_ = w & 0x7FFF; }

    // platform::runGeometryTests on a PC: runs a test list (no vertices, no swap) and reads the results.
    GxTestResults runTests(const uint32_t *words, int count);

    // --- What the CPU can read back (GXSTAT, *_RESULT registers) ---
    bool boxTestResult() const { return boxResult_; }                // GXSTAT bit 1
    const int32_t *positionTestResult() const { return positionResult_; } // POS_RESULT x y z w (20.12)
    const int16_t *vectorTestResult() const { return vectorResult_; } // VEC_RESULT x y z (4.12)
    bool stackError() const { return stackError_; }                  // GXSTAT bit 15
    void acknowledgeStackError();                                    // writing 1 to bit 15
    int positionStackLevel() const { return positionPointer_ & 31; } // GXSTAT bits 8-12
    int projectionStackLevel() const { return projectionPointer_; }  // GXSTAT bit 13

    // The matrices, in the hardware's row-vector layout (gx_matrix.h): CLIPMTX_RESULT and
    // VECMTX_RESULT, and the others for tests.
    const GxMatrix4x4 &clipMatrix() const { return clip_; }
    const GxMatrix4x4 &positionMatrix() const { return position_; }
    const GxMatrix4x4 &vectorMatrix() const { return vector_; }
    const GxMatrix4x4 &projectionMatrix() const { return projection_; }
    const GxMatrix4x4 &textureMatrix() const { return texture_; }
    // The current vertex colour (6 bits per channel) and texture coordinates (1.11.4).
    uint8_t colorR() const { return color_[0]; }
    uint8_t colorG() const { return color_[1]; }
    uint8_t colorB() const { return color_[2]; }
    int16_t texS() const { return texCoord_[0]; }
    int16_t texT() const { return texCoord_[1]; }

private:
    struct Light
    {
        int32_t direction[3] = {}; // after the directional matrix, 20.12
        int32_t half[3] = {};      // (direction + line of sight) / 2
        uint8_t color[3] = {};     // 5 bits
    };
    // A vertex of the primitive being assembled, and where it went in vertex RAM (-1: not
    // stored, or not shareable).
    struct PrimitiveVertex
    {
        GxClipVertex v;
        int ram = -1;
    };

    GxMatrix4x4 &current(); // the matrix the mode names (Position in modes 1 and 2)
    void changed();         // after the position or projection matrix changed
    void apply(void (*operation)(GxMatrix4x4 &, const GxMatrix4x4 &), const GxMatrix4x4 &m, bool vectorToo);
    void push();
    void pop(int count);
    void store(int slot);
    void restore(int slot);

    void vertex(int16_t x, int16_t y, int16_t z);
    void normal(uint32_t parameter);
    void lightVector(uint32_t parameter);
    void texCoord(uint32_t parameter);
    void boxTest(const uint32_t *parameters);
    void begin(GxPrimitive primitive);
    void swapBuffers(uint32_t parameter);

    void polygon(PrimitiveVertex *const *vertices, int count, bool shareable);
    GxScreenVertex toScreen(const GxClipVertex &v) const;
    int textureMode() const { return int(textureImage_ >> 30); }

    // Matrices, stacks (GBATEK, "DS 3D Matrix Stack").
    int mode_ = 0;
    GxMatrix4x4 projection_, position_, vector_, texture_, clip_;
    GxMatrix4x4 projectionStack_, textureStack_;
    GxMatrix4x4 positionStack_[32], vectorStack_[32]; // slot 31 exists but sets the error flag
    int projectionPointer_ = 0, texturePointer_ = 0; // 0..1
    int positionPointer_ = 0;                        // 0..63 (6 bits)
    bool stackError_ = false;

    // Vertex state.
    int16_t last_[3] = {};      // the last vertex as given (VTX_XY and VTX_DIFF reuse it)
    uint8_t color_[3] = {};     // 6 bits
    int16_t rawTexCoord_[2] = {}; // as TEXCOORD gave them
    int16_t texCoord_[2] = {};    // after the texture-coordinate mode
    uint32_t pendingAttributes_ = 0, attributes_ = 0; // POLYGON_ATTR: written, latched at BEGIN
    uint32_t textureImage_ = 0, paletteBase_ = 0;

    // Material and lights.
    uint8_t diffuse_[3] = {}, ambient_[3] = {}, specular_[3] = {}, emission_[3] = {};
    bool shininessTable_ = false;
    uint8_t shininess_[128] = {};
    Light lights_[4];

    int viewport_[4] = {0, 0, 255, 191}; // x1, y1, x2, y2 (y from the bottom)
    int screenWidth_ = SCREEN_WIDTH, screenHeight_ = SCREEN_HEIGHT;
    uint16_t source_ = GX_NO_SOURCE; // the list's call being run (run(list)), for polygons' source
    uint16_t oneDotDepth_ = 0x7FFF;

    // The primitive being assembled.
    bool inPrimitive_ = false;
    GxPrimitive primitive_ = GxPrimitive::Triangles;
    PrimitiveVertex primitiveVertices_[4];
    int pending_ = 0;   // vertices in primitiveVertices_
    int stripIndex_ = 0; // polygons made so far by this strip

    // Test results.
    bool boxResult_ = false;
    int32_t positionResult_[4] = {};
    int16_t vectorResult_[3] = {};

    // Polygon and vertex RAM: two frames (the one shown, the one being built).
    std::vector<PolygonList> lists_ = std::vector<PolygonList>(2);
    int shown_ = 0;
};
