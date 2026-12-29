// What the raw cube draws (source/raw_cube.h), as plain functions: the commands for the cube and,
// for the special passes' still scenes (docs/learning/3d.html, section 5i), a floor with a shadow volume and
// the rear plane bitmap. tests/platform/test_rendering_engine.cpp draws the same frames on the PC
// renderer and compares them with melonDS screenshots of `run cube_edges` etc., so both sides
// share this file.

#pragma once

#include "duality/core/color.h"
#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/platform/three_d/geometry_list.h"

#include <cstdint>

// A face: its colour and its corners, counter-clockwise seen from outside (the front side).
struct CubeFace
{
    uint16_t colour;
    int8_t corners[4][3];
};
inline constexpr CubeFace CUBE_FACES[6] = {
    {rgb15(31, 8, 8), {{-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}}},       // +z: red
    {rgb15(8, 31, 8), {{1, -1, -1}, {-1, -1, -1}, {-1, 1, -1}, {1, 1, -1}}},   // -z: green
    {rgb15(8, 8, 31), {{1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {1, 1, 1}}},       // +x: blue
    {rgb15(31, 31, 8), {{-1, -1, -1}, {-1, -1, 1}, {-1, 1, 1}, {-1, 1, -1}}},  // -x: yellow
    {rgb15(8, 31, 31), {{-1, 1, 1}, {1, 1, 1}, {1, 1, -1}, {-1, 1, -1}}},      // +y: cyan
    {rgb15(31, 8, 31), {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}}},  // -y: magenta
};
// Each face's texture coordinates, in texels: the 8x8 checker twice across.
inline constexpr int FACE_TEXELS[4][2] = {{0, 0}, {16, 0}, {16, 16}, {0, 16}};

// How the cube is drawn this frame.
struct RawCubeLook
{
    EulerAngles angles;
    uint32_t imageParameter = 0;   // TEXIMAGE_PARAM; 0: untextured
    uint32_t paletteParameter = 0; // PLTT_BASE
    bool backFaces = false, wireframe = false;
    uint8_t polygonId = 0;         // edge marking: its outline's colour is EDGE_COLOR[id / 8]
    bool shadowVolume = false;     // a floor under the cube, and the cube's shadow volume on it
};

// The polygon IDs of the shadow scene: the cube and its shadow share one, so the shadow skips the cube.
inline constexpr uint8_t SHADOW_CASTER_ID = 1;
inline constexpr uint8_t FLOOR_ID = 2;

// A box's six faces from `low` to `high`, counter-clockwise from outside, in one colour.
inline void addBox(GeometryList &gx, Vector3 low, Vector3 high)
{
    gx.begin(GxPrimitive::Quads);
    for (const CubeFace &face : CUBE_FACES)
        for (int i = 0; i < 4; i++)
            gx.vertex(Vector3{face.corners[i][0] < 0 ? low.x : high.x, face.corners[i][1] < 0 ? low.y : high.y,
                              face.corners[i][2] < 0 ? low.z : high.z});
    gx.end();
}

// The cube at (0, 0, -4), seen from the origin (the camera looking down -z), 70 degrees high.
inline void drawRawCube(GeometryList &gx, const RawCubeLook &look)
{
    gx.viewport(0, 0, 255, 191);
    gx.matrixMode(GxMatrixMode::Projection);
    // 70 degrees high (6372 binary radians), the DS's 4:3, drawn from 0.25 to 32 units away.
    gx.matrixLoad(Projection::createPerspective(6372, fx12(4) / 3, 0.25_fx, 32_fx).toGx());
    gx.matrixMode(GxMatrixMode::PositionVector);
    Transform3D model;
    model.basis = Basis::fromEuler(look.angles);
    model.origin = Vector3{0, 0, -4};
    gx.matrixLoad(model.toGx());

    GxPolygonAttributes attributes;
    attributes.back = look.backFaces;
    attributes.alpha = look.wireframe ? 0 : 31;
    attributes.id = look.shadowVolume ? SHADOW_CASTER_ID : look.polygonId;
    gx.polygonAttributes(attributes);
    gx.textureImage(look.imageParameter); // format 0: no texture, the colours alone
    if (look.imageParameter)
        gx.paletteBase(look.paletteParameter);
    gx.begin(GxPrimitive::Quads);
    for (const CubeFace &face : CUBE_FACES)
    {
        gx.color(face.colour);
        for (int i = 0; i < 4; i++)
        {
            gx.texCoord(FACE_TEXELS[i][0] * 16, FACE_TEXELS[i][1] * 16);
            gx.vertex(Vector3{face.corners[i][0], face.corners[i][1], face.corners[i][2]});
        }
    }
    gx.end();
    if (!look.shadowVolume)
        return;

    // The floor, 1.6 below the cube's centre, in the camera's space.
    gx.matrixIdentity();
    GxPolygonAttributes floor;
    floor.id = FLOOR_ID;
    gx.polygonAttributes(floor);
    gx.textureImage(0);
    gx.color(rgb15(22, 22, 20));
    gx.begin(GxPrimitive::Quads);
    gx.vertex(Vector3{fx12(-7) / 2, fx12(-8) / 5, fx12(-3) / 2});
    gx.vertex(Vector3{fx12(7) / 2, fx12(-8) / 5, fx12(-3) / 2});
    gx.vertex(Vector3{fx12(7) / 2, fx12(-8) / 5, fx12(-15) / 2});
    gx.vertex(Vector3{fx12(-7) / 2, fx12(-8) / 5, fx12(-15) / 2});
    gx.end();

    // The shadow volume: a box straight down from inside the cube through the floor, sent twice
    // (GBATEK "DS 3D Shadow Polygons"): its far sides as the mask (ID 0, marks where the floor
    // hides them), then its near sides as the shadow (the caster's ID, black, translucent), drawn
    // on the marked pixels. Both translucent, so after the opaque floor; in this order, so the
    // frame sorts translucent polygons by hand (RawThreeDRegisters::swap.manualSort).
    const Vector3 low{fx12(-4) / 5, fx12(-5) / 2, fx12(-24) / 5}, high{fx12(4) / 5, fx12(-1) / 2, fx12(-16) / 5};
    GxPolygonAttributes mask;
    mask.mode = GxPolygonMode::Shadow;
    mask.front = false;
    mask.back = true;
    mask.alpha = 16;
    mask.id = 0;
    gx.polygonAttributes(mask);
    gx.color(0);
    addBox(gx, low, high);
    GxPolygonAttributes shadow = mask;
    shadow.front = true;
    shadow.back = false;
    shadow.alpha = 20;
    shadow.id = SHADOW_CASTER_ID;
    gx.polygonAttributes(shadow);
    addBox(gx, low, high);
}

// The rear plane bitmap's pixels (256 x 256; docs/learning/3d.html 5i): colour (rgb15, bit 15 opaque) and
// depth (CLEAR_DEPTH's 15 bits, bit 15 fog). A blue sky with lighter stripes every 16 rows,
// transparent from row 160 down (the 2D backdrop shows); columns 96..159 are near (depth 30900, as
// far as the cube's middle: they cut through it), the rest far. The scene scrolls it 32 left.
inline uint16_t rearPlaneColour(int /*x*/, int y)
{
    if (y >= 160)
        return 0;
    const int stripe = (y / 16) & 1;
    return uint16_t(0x8000 | rgb15(4 + stripe * 6, 8 + y / 12 + stripe * 6, 20 + stripe * 6));
}
inline uint16_t rearPlaneDepth(int x, int /*y*/) { return x >= 96 && x < 160 ? 30900 : 0x7FFF; }
inline constexpr uint16_t REAR_PLANE_SCROLL = 32; // CLRIMAGE_OFFSET: x 32, y 0
