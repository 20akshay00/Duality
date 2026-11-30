// The raw cube (scenes/raw.scene.json): a spinning cube drawn with the raw 3D commands, the level
// beneath the 3D nodes (docs/3d.html, section 4b; the nodes: scenes/cube.scene.json). Each frame process() adds to the
// frame's command list (tree()->geometry()): the viewport, a perspective projection, the cube's
// matrix, its polygon attributes and texture, then six quads with a colour and texture coordinates
// per corner. The engine ends the list (SWAP_BUFFERS) and the DS sends it to the hardware at the
// end of the frame. A small checker texture is uploaded into 3D texture memory at ready().
//
// The project's VRAM recipe is "3D" (a texture bank) and its screen plan gives the top screen's
// BG0 the 3D picture. The scene has no Camera3D, so the 3D renderer adds nothing after these
// commands. The PC host runs the list through its models of the geometry and rendering engines
// (docs/3d.html, 5d and 5e); its resource monitor (F4) counts the polygons kept. Start: the node
// scene. scenes/cube_still.scene.json holds the cube still at 30 and 45 degrees: the pose
// tests/platform/test_rendering_engine.cpp compares with a melonDS screenshot.

#pragma once

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/core/math/projection.h"
#include "duality/core/math/transform3d.h"
#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/tree/scene_tree.h" // tree()->geometry(): the frame's GeometryList
#include "duality/render/textures_3d.h"

// An 8x8 checker in Palette4: 2 bits a texel, the leftmost in the low bits; squares of 4x4 texels
// in colours 1 and 2.
inline constexpr uint8_t CHECKER_TEXELS[16] = {0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA,
                                               0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55};
inline constexpr uint16_t CHECKER_COLOURS[4] = {0, rgb15(31, 31, 31), rgb15(18, 18, 20), 0};
inline const Texture3DData CHECKER{TexelFormat::Palette4, 8, 8, 8, 8, false, 4, CHECKER_COLOURS, CHECKER_TEXELS, nullptr};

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

/// Spins a cube drawn with the raw 3D commands.
class RawCube : public Node2D
{
    DL_NODE(RawCube, Node2D)

public:
    /// How far the cube turns each frame about its vertical axis, in binary radians (32768 = one turn).
    int spin = 160;
    /// The cube's turn about the horizontal axis at the start, in binary radians (32768 = one turn).
    int startTurnX = 0;
    /// The cube's turn about the vertical axis at the start, in binary radians (32768 = one turn).
    int startTurnY = 0;

    void ready() override
    {
        angles_.x = startTurnX & 0x7FFF;
        angles_.y = startTurnY & 0x7FFF;
        checker_ = textures_3d::upload(CHECKER);
        // 70 degrees high (6372 binary radians), the DS's 4:3, drawn from 0.25 to 32 units away.
        projection_ = Projection::createPerspective(6372, fx12(4) / 3, 0.25_fx, 32_fx).toGx();
    }

    void onExitTree() override { textures_3d::release(checker_); }

    void process() override
    {
        if (input::pressed("texture"))
            textured_ = !textured_;
        if (input::pressed("back_faces"))
            backFaces_ = !backFaces_;
        if (input::pressed("wireframe"))
            wireframe_ = !wireframe_;
        if (input::pressed("pause_spin"))
            spinning_ = !spinning_;
        if (input::pressed("next_scene"))
            tree()->changeScene("cube");
        const int turn = 256;
        angles_.y += (input::held("turn_right") ? turn : 0) - (input::held("turn_left") ? turn : 0);
        angles_.x += (input::held("turn_down") ? turn : 0) - (input::held("turn_up") ? turn : 0);
        if (spinning_)
        {
            angles_.y += spin;
            angles_.x += spin / 3;
        }
        angles_.x &= 0x7FFF;
        angles_.y &= 0x7FFF;
        draw();
    }

private:
    void draw()
    {
        GeometryList *gx = tree()->geometry();
        if (!gx)
            return; // not on the main engine's tree (or the editor's preview)
        gx->viewport(0, 0, 255, 191);
        gx->matrixMode(GxMatrixMode::Projection);
        gx->matrixLoad(projection_);
        gx->matrixMode(GxMatrixMode::PositionVector); // the camera at the origin, looking down -z
        Transform3D model;
        model.basis = Basis::fromEuler(angles_);
        model.origin = Vector3{0, 0, -4};
        gx->matrixLoad(model.toGx());

        GxPolygonAttributes attributes;
        attributes.back = backFaces_;
        attributes.alpha = wireframe_ ? 0 : 31;
        gx->polygonAttributes(attributes);
        if (textured_ && checker_.current())
        {
            gx->textureImage(checker_.imageParameter);
            gx->paletteBase(checker_.paletteParameter);
        }
        else
            gx->textureImage(0); // format 0: no texture, the colours alone

        gx->begin(GxPrimitive::Quads);
        for (const CubeFace &face : CUBE_FACES)
        {
            gx->color(face.colour);
            for (int i = 0; i < 4; i++)
            {
                gx->texCoord(FACE_TEXELS[i][0] * 16, FACE_TEXELS[i][1] * 16);
                gx->vertex(Vector3{face.corners[i][0], face.corners[i][1], face.corners[i][2]});
            }
        }
        gx->end();
    }

    EulerAngles angles_;
    GxMatrix4x4 projection_;
    UploadedTexture3D checker_;
    bool textured_ = true, backFaces_ = false, wireframe_ = false, spinning_ = true;
};
