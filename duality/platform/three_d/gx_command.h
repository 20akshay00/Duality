// The geometry engine's commands (docs/learning/3d.html, section 4; GBATEK "DS 3D Geometry Commands"):
// their codes, how many parameter words each takes, and the parameters' encodings. Plain
// constexpr data, the "Gx" level beneath GeometryList (platform/three_d/geometry_list.h), which packs
// them into a list; the DS feeds the list to the hardware, the PC host reads it back (3D-5).
//
// Names are GBATEK's (MTX_LOAD_4x3 -> MatrixLoad4x3). Fixed-point formats, from GBATEK:
//   vertex (VTX_16)   1.3.12 per axis, two words: x | y << 16, then z  (the range is -8 .. 8)
//   normal            1.0.9 per axis, 10 bits each, x | y << 10 | z << 20
//   texture coords    1.11.4 texels, s | t << 16
//   colours           rgb15: r | g << 5 | b << 10, 5 bits each

#pragma once

#include <cstdint>

enum class GxCommand : uint8_t
{
    Nop = 0x00,
    MatrixMode = 0x10,     // which matrix the matrix commands act on (GxMatrixMode)
    MatrixPush = 0x11,     // the current matrix onto its stack
    MatrixPop = 0x12,      // pop n (6-bit signed) matrices
    MatrixStore = 0x13,    // into stack slot n (0..30)
    MatrixRestore = 0x14,  // from stack slot n
    MatrixIdentity = 0x15,
    MatrixLoad4x4 = 0x16,
    MatrixLoad4x3 = 0x17,
    MatrixMultiply4x4 = 0x18,
    MatrixMultiply4x3 = 0x19,
    MatrixMultiply3x3 = 0x1A,
    MatrixScale = 0x1B,
    MatrixTranslate = 0x1C,
    Color = 0x20,          // the vertex colour (rgb15)
    Normal = 0x21,         // the normal: lights the next vertices
    TexCoord = 0x22,
    Vertex16 = 0x23,       // a vertex, 1.3.12 (two words)
    Vertex10 = 0x24,       // a vertex, 1.3.6 (one word)
    VertexXY = 0x25,       // a vertex sharing z with the last one
    VertexXZ = 0x26,
    VertexYZ = 0x27,
    VertexDiff = 0x28,     // a vertex as an offset from the last one
    PolygonAttributes = 0x29, // applies at the next Begin
    TextureImage = 0x2A,   // TEXIMAGE_PARAM: where the texture is, its size and format
    PaletteBase = 0x2B,    // PLTT_BASE
    DiffuseAmbient = 0x30, // material colours
    SpecularEmission = 0x31,
    LightVector = 0x32,
    LightColor = 0x33,
    Shininess = 0x34,      // 32 words: the specular table
    Begin = 0x40,          // BEGIN_VTXS: a primitive type (GxPrimitive)
    End = 0x41,            // END_VTXS: does nothing on the hardware (OpenGL's habit)
    SwapBuffers = 0x50,    // ends the frame's list; the swap happens at the next VBlank
    Viewport = 0x60,
    BoxTest = 0x70,
    PositionTest = 0x71,
    VectorTest = 0x72,
};

// Parameter words a command takes; -1 for a code that isn't a command (the hardware ignores
// those and takes no parameters for them).
constexpr int gxParameterCount(GxCommand command)
{
    switch (command)
    {
    case GxCommand::Nop:
    case GxCommand::MatrixPush:
    case GxCommand::MatrixIdentity:
    case GxCommand::End:
        return 0;
    case GxCommand::MatrixMode:
    case GxCommand::MatrixPop:
    case GxCommand::MatrixStore:
    case GxCommand::MatrixRestore:
    case GxCommand::Color:
    case GxCommand::Normal:
    case GxCommand::TexCoord:
    case GxCommand::Vertex10:
    case GxCommand::VertexXY:
    case GxCommand::VertexXZ:
    case GxCommand::VertexYZ:
    case GxCommand::VertexDiff:
    case GxCommand::PolygonAttributes:
    case GxCommand::TextureImage:
    case GxCommand::PaletteBase:
    case GxCommand::DiffuseAmbient:
    case GxCommand::SpecularEmission:
    case GxCommand::LightVector:
    case GxCommand::LightColor:
    case GxCommand::Begin:
    case GxCommand::SwapBuffers:
    case GxCommand::Viewport:
    case GxCommand::VectorTest:
        return 1;
    case GxCommand::Vertex16:
    case GxCommand::PositionTest:
        return 2;
    case GxCommand::MatrixScale:
    case GxCommand::MatrixTranslate:
    case GxCommand::BoxTest:
        return 3;
    case GxCommand::MatrixMultiply3x3:
        return 9;
    case GxCommand::MatrixLoad4x3:
    case GxCommand::MatrixMultiply4x3:
        return 12;
    case GxCommand::MatrixLoad4x4:
    case GxCommand::MatrixMultiply4x4:
        return 16;
    case GxCommand::Shininess:
        return 32;
    }
    return -1;
}

constexpr bool isGxVertex(GxCommand c) { return c >= GxCommand::Vertex16 && c <= GxCommand::VertexDiff; }

// MTX_MODE's parameter.
enum class GxMatrixMode : uint8_t
{
    Projection = 0,
    Position = 1,         // the position matrix alone
    PositionVector = 2,   // position and vector (directional) together: what models use
    Texture = 3,
};

// BEGIN_VTXS's parameter.
enum class GxPrimitive : uint8_t
{
    Triangles = 0,     // three vertices each
    Quads = 1,         // four each
    TriangleStrip = 2, // three, then one per triangle
    QuadStrip = 3,     // four, then two per quad
};

// Polygons a primitive makes of `vertices`, and whether that many close it (a list that swaps
// with an unclosed primitive locks the 3D hardware up for good: GBATEK, SWAP_BUFFERS).
constexpr int gxPolygons(GxPrimitive p, int vertices)
{
    switch (p)
    {
    case GxPrimitive::Triangles:     return vertices / 3;
    case GxPrimitive::Quads:         return vertices / 4;
    case GxPrimitive::TriangleStrip: return vertices >= 3 ? vertices - 2 : 0;
    case GxPrimitive::QuadStrip:     return vertices >= 4 ? (vertices - 2) / 2 : 0;
    }
    return 0;
}
constexpr bool gxPrimitiveComplete(GxPrimitive p, int vertices)
{
    switch (p)
    {
    case GxPrimitive::Triangles:     return vertices % 3 == 0;
    case GxPrimitive::Quads:         return vertices % 4 == 0;
    case GxPrimitive::TriangleStrip: return vertices == 0 || vertices >= 3;
    case GxPrimitive::QuadStrip:     return vertices == 0 || (vertices >= 4 && vertices % 2 == 0);
    }
    return false;
}

// --- Parameter encodings --------------------------------------------------------------------

// VTX_16 from 1.3.12 raw values (an fx12's raw()): -32768 .. 32767, that is -8 .. 8.
constexpr uint32_t gxVertex16XY(int32_t x, int32_t y) { return (uint32_t(x) & 0xFFFFu) | (uint32_t(y) & 0xFFFFu) << 16; }
constexpr uint32_t gxVertex16Z(int32_t z) { return uint32_t(z) & 0xFFFFu; }
constexpr bool gxVertex16Fits(int32_t raw) { return raw >= -32768 && raw <= 32767; }

// NORMAL from fx12 raw values (a unit vector): 1.0.9, so 1.0 becomes 511 (one step short).
constexpr uint32_t gxNormalAxis(int32_t raw)
{
    const int32_t v = raw >> 3;
    return uint32_t(v > 511 ? 511 : v < -512 ? -512 : v) & 0x3FFu;
}
constexpr uint32_t gxNormal(int32_t x, int32_t y, int32_t z)
{
    return gxNormalAxis(x) | gxNormalAxis(y) << 10 | gxNormalAxis(z) << 20;
}

// Lights and materials. LIGHT_VECTOR: light n's direction (where its light travels), 1.0.9 per
// axis like a normal, turned by the current directional matrix when the command runs.
// LIGHT_COLOR: light n's colour. DIF_AMB / SPE_EMI: the material's colours (rgb15), for the
// vertices that follow a NORMAL.
constexpr uint32_t gxLightVector(int light, int32_t x, int32_t y, int32_t z)
{
    return gxNormal(x, y, z) | uint32_t(light & 3) << 30;
}
constexpr uint32_t gxLightColor(int light, uint16_t rgb) { return uint32_t(rgb & 0x7FFF) | uint32_t(light & 3) << 30; }
// `diffuseAsColor`: the diffuse colour also becomes the vertex colour (as COLOR would set it).
constexpr uint32_t gxDiffuseAmbient(uint16_t diffuse, uint16_t ambient, bool diffuseAsColor = false)
{
    return uint32_t(diffuse & 0x7FFF) | uint32_t(diffuseAsColor) << 15 | uint32_t(ambient & 0x7FFF) << 16;
}
// `shininessTable`: specular light goes through the 128-entry SHININESS table.
constexpr uint32_t gxSpecularEmission(uint16_t specular, uint16_t emission, bool shininessTable = false)
{
    return uint32_t(specular & 0x7FFF) | uint32_t(shininessTable) << 15 | uint32_t(emission & 0x7FFF) << 16;
}

// TEXCOORD: s and t in texels, 1.11.4 (16ths of a texel).
constexpr uint32_t gxTexCoord(int32_t s16, int32_t t16) { return (uint32_t(s16) & 0xFFFFu) | (uint32_t(t16) & 0xFFFFu) << 16; }

// VIEWPORT: the 3D picture's rectangle in screen pixels, x1..x2, y1..y2 inclusive, y counted
// from the BOTTOM (the hardware's way). The whole screen: gxViewport(0, 0, 255, 191).
constexpr uint32_t gxViewport(int x1, int y1, int x2, int y2)
{
    return uint32_t(x1 & 0xFF) | uint32_t(y1 & 0xFF) << 8 | uint32_t(x2 & 0xFF) << 16 | uint32_t(y2 & 0xFF) << 24;
}

// Multipass (3D-16, docs/learning/3d.html section 6b): which part of the screen a list draws. Whole: all
// of it; Left / Right: x 0..127 or 128..255, each with its half of the view stretched over it.
enum class ScreenHalf : uint8_t
{
    Whole,
    Left,
    Right
};

// POLYGON_ATTR (takes effect at the next Begin).
enum class GxPolygonMode : uint8_t
{
    Modulation = 0, // texture x vertex colour
    Decal = 1,      // texture over the vertex colour by the texture's alpha
    ToonHighlight = 2, // the toon / highlight table (DISP3DCNT says which)
    Shadow = 3,     // shadow volumes
};
struct GxPolygonAttributes
{
    uint8_t lights = 0;          // bit n: light n lights it (0..15)
    GxPolygonMode mode = GxPolygonMode::Modulation;
    bool front = true;           // draw front faces
    bool back = false;           // draw back faces
    bool translucentDepth = false; // translucent pixels write depth too
    bool farPlaneClipped = false;  // polygons crossing the far plane: false hides them whole, true clips
    bool oneDotShown = true;     // 1-dot polygons behind DISP_1DOT_DEPTH: shown
    bool depthEqual = false;     // depth test "equal" instead of "less"
    bool fog = false;
    uint8_t alpha = 31;          // 0 wireframe, 1..30 translucent, 31 solid
    uint8_t id = 0;              // 0..63: edge marking, shadows, translucency
};
constexpr uint32_t gxPolygonAttributes(const GxPolygonAttributes &a)
{
    return uint32_t(a.lights & 0xF) | uint32_t(a.mode) << 4 | uint32_t(a.back) << 6 | uint32_t(a.front) << 7 |
           uint32_t(a.translucentDepth) << 11 | uint32_t(a.farPlaneClipped) << 12 | uint32_t(a.oneDotShown) << 13 |
           uint32_t(a.depthEqual) << 14 | uint32_t(a.fog) << 15 | uint32_t(a.alpha & 31) << 16 |
           uint32_t(a.id & 63) << 24;
}

// TEXIMAGE_PARAM. `format` is a TexelFormat's value (platform/three_d/texel_format.h: 1..7; 0 no texture),
// sides 8..1024 (powers of two), the offset in bytes into texture memory (a multiple of 8).
enum class GxTexCoordSource : uint8_t
{
    None = 0,     // texture coordinates as given
    TexCoord = 1, // through the texture matrix
    Normal = 2,   // from the normals (sphere maps)
    Vertex = 3,   // from the vertices
};
struct GxTextureImage
{
    int32_t offset = 0;
    int width = 8, height = 8;
    uint8_t format = 0;
    bool repeatS = true, repeatT = true;
    bool flipS = false, flipT = false; // repeat mirrored
    bool colour0Transparent = false;   // Palette4/16/256: entry 0 is transparent
    GxTexCoordSource source = GxTexCoordSource::None;
};
constexpr uint32_t gxSideCode(int side) // 8 -> 0, 16 -> 1, .. 1024 -> 7
{
    uint32_t code = 0;
    while (code < 7 && (8 << code) < side)
        code++;
    return code;
}
constexpr uint32_t gxTextureImage(const GxTextureImage &t)
{
    return (uint32_t(t.offset >> 3) & 0xFFFFu) | uint32_t(t.repeatS) << 16 | uint32_t(t.repeatT) << 17 |
           uint32_t(t.flipS) << 18 | uint32_t(t.flipT) << 19 | gxSideCode(t.width) << 20 | gxSideCode(t.height) << 23 |
           uint32_t(t.format & 7) << 26 | uint32_t(t.colour0Transparent) << 29 | uint32_t(t.source) << 30;
}
// PLTT_BASE: the palette's byte offset into palette memory: in 8-byte steps for Palette4
// (format 2), 16-byte steps for the others.
constexpr uint32_t gxPaletteBase(int32_t offset, uint8_t format)
{
    return uint32_t(offset >> (format == 2 ? 3 : 4)) & 0x1FFFu;
}

// SWAP_BUFFERS.
struct GxSwap
{
    bool manualSort = false; // translucent polygons in the order given (else sorted by y)
    bool wBuffer = false;    // depth by w (perspective) instead of z
    bool operator==(const GxSwap &) const = default;
};
constexpr uint32_t gxSwap(const GxSwap &s) { return uint32_t(s.manualSort) | uint32_t(s.wBuffer) << 1; }

// --- Tests (3D-17, docs/learning/phase-log.md "3D-17") --------------------------------------------------
// BOX_TEST: a box from corner (x, y, z) with sizes (w, h, d), raw 1.3.12 through the current clip matrix;
// each corner plus size must stay within 16 bits (GBATEK). The result says whether any of the box's six
// faces is in the view volume, so a box enclosing the whole view volume tests outside.
// GBATEK: polygons crossing the far plane and 1-dot polygons must be enabled first (POLYGON_ATTR bits 12
// and 13, applied by an empty BEGIN / END), and no test inside a BEGIN / END.
constexpr uint32_t gxBoxTestXY(int32_t x, int32_t y) { return gxVertex16XY(x, y); }
constexpr uint32_t gxBoxTestZW(int32_t z, int32_t w) { return gxVertex16XY(z, w); }
constexpr uint32_t gxBoxTestHD(int32_t h, int32_t d) { return gxVertex16XY(h, d); }
// POS_TEST takes a VTX_16's two words (and overwrites the last vertex, as VTX_16 would).

// What the CPU reads back after tests (GXSTAT bit 1, POS_RESULT, VEC_RESULT).
struct GxTestResults
{
    bool ran = false;           // false: the geometry engine wasn't free, nothing ran (results unknown)
    bool boxInside = false;     // the last BOX_TEST: a face of the box is in the view volume
    int32_t position[4] = {};   // the last POS_TEST: clip x, y, z, w (20.12)
    int16_t vector[3] = {};     // the last VEC_TEST: x, y, z (4.12)
};

// --- Registers outside the command list (written in VBlank) --------------------------------

// DISP3DCNT: what the rendering engine does with the whole picture.
namespace gx_control {
constexpr uint16_t TEXTURES = 1 << 0;        // texture mapping
constexpr uint16_t HIGHLIGHT = 1 << 1;       // ToonHighlight polygons use highlight shading, not toon
constexpr uint16_t ALPHA_TEST = 1 << 2;
constexpr uint16_t ALPHA_BLENDING = 1 << 3;  // translucent polygons blend (else they draw solid)
constexpr uint16_t ANTIALIASING = 1 << 4;
constexpr uint16_t EDGE_MARKING = 1 << 5;
constexpr uint16_t FOG_ALPHA_ONLY = 1 << 6;
constexpr uint16_t FOG = 1 << 7;
constexpr uint16_t LINE_UNDERFLOW = 1 << 12; // read: a line wasn't ready in time; write 1: acknowledge
constexpr uint16_t RAM_OVERFLOW = 1 << 13;   // read: polygon or vertex RAM ran full; write 1: acknowledge
constexpr uint16_t REAR_PLANE_BITMAP = 1 << 14;
constexpr uint16_t DEFAULT = TEXTURES | ALPHA_BLENDING;
} // namespace gx_control

// CLEAR_COLOR: what shows where no polygon is: rgb15, its alpha (0 transparent: the 2D layers
// behind show through .. 31 opaque), its polygon ID (edge marking), and whether fog covers it.
constexpr uint32_t gxClearColor(uint16_t rgb, int alpha, int polygonId = 0, bool fog = false)
{
    return uint32_t(rgb & 0x7FFF) | uint32_t(fog) << 15 | uint32_t(alpha & 31) << 16 | uint32_t(polygonId & 63) << 24;
}
constexpr uint16_t GX_CLEAR_DEPTH_FAR = 0x7FFF; // CLEAR_DEPTH: the rear plane's depth, 15 bits
