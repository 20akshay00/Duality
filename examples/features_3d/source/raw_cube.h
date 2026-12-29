// The raw cube (scenes/raw.scene.json): a spinning cube drawn with the raw 3D commands, the level
// beneath the 3D nodes (docs/learning/3d.html, section 4b; the nodes: scenes/cube.scene.json). Each frame process() adds to the
// frame's command list (tree()->geometry()): the viewport, a perspective projection, the cube's
// matrix, its polygon attributes and texture, then six quads with a colour and texture coordinates
// per corner (source/raw_cube_scene.h). The engine ends the list (SWAP_BUFFERS) and the DS sends it
// to the hardware at the end of the frame. A small checker texture is uploaded into 3D texture memory at ready().
//
// The project's VRAM recipe is "3D" (a texture bank) and its screen plan gives the top screen's
// BG0 the 3D picture. The scene has no Camera3D, so the 3D renderer adds nothing after these
// commands. The PC host runs the list through its models of the geometry and rendering engines
// (docs/learning/3d.html, 5d and 5e); its resource monitor (F4) counts the polygons kept. Start: the node
// scene. scenes/cube_still.scene.json holds the cube still at 30 and 45 degrees: the pose
// tests/platform/test_rendering_engine.cpp compares with a melonDS screenshot.
//
// The special passes (docs/learning/3d.html, section 5i) are set through the raw registers
// (tree()->rawThreeD()): scenes/cube_edges (edge marking), cube_smooth (antialiasing),
// cube_shadow (a shadow volume on a floor) and cube_rear (the rear plane bitmap, with the
// "3DAllVram" recipe: it takes texture slots 2 and 3) hold the same pose for their screenshots.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/tree/scene_tree.h" // tree()->geometry(): the frame's GeometryList
#include "duality/render/textures/textures_3d.h"
#include "raw_cube_scene.h"

// An 8x8 checker in Palette4: 2 bits a texel, the leftmost in the low bits; squares of 4x4 texels
// in colours 1 and 2.
inline constexpr uint8_t CHECKER_TEXELS[16] = {0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA,
                                               0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55};
inline constexpr uint16_t CHECKER_COLOURS[4] = {0, rgb15(31, 31, 31), rgb15(18, 18, 20), 0};
inline const Texture3DData CHECKER{TexelFormat::Palette4, 8, 8, 8, 8, false, 4, CHECKER_COLOURS, CHECKER_TEXELS, nullptr};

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
    /// Outlines the cube in yellow where it meets the background (edge marking).
    bool edgeMarking = false;
    /// Smooths the cube's edges (antialiasing).
    bool antialiasing = false;
    /// Puts a floor under the cube with the cube's shadow on it (a shadow volume).
    bool shadowVolume = false;
    /// Draws a striped sky behind the cube whose middle band is nearer than the cube's back
    /// (the rear plane bitmap). Needs the "3DAllVram" VRAM recipe.
    bool rearPlane = false;

    void ready() override
    {
        angles_.x = startTurnX & 0x7FFF;
        angles_.y = startTurnY & 0x7FFF;
        if (rearPlane) // first: it takes slots 2 and 3 whole, before a texture lands there
            uploadRearPlane();
        checker_ = textures_3d::upload(CHECKER);
    }

    void onExitTree() override
    {
        textures_3d::release(checker_);
        textures_3d::releaseRearPlane(rearPlane_);
    }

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
            tree()->changeScene("sparks");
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
    void uploadRearPlane()
    {
        rearPlane_ = textures_3d::reserveRearPlane();
        uint16_t colours[REAR_PLANE_SIDE], depths[REAR_PLANE_SIDE];
        for (int y = 0; y < REAR_PLANE_SIDE; y++)
        {
            for (int x = 0; x < REAR_PLANE_SIDE; x++)
            {
                colours[x] = rearPlaneColour(x, y);
                depths[x] = rearPlaneDepth(x, y);
            }
            textures_3d::writeRearPlane(rearPlane_, y, colours, depths);
        }
    }

    void draw()
    {
        GeometryList *gx = tree()->geometry();
        if (!gx)
            return; // not on the main engine's tree (or the editor's preview)
        if (edgeMarking || antialiasing || shadowVolume || rearPlane)
            if (RawThreeDRegisters *raw = tree()->rawThreeD())
                setRegisters(*raw);
        RawCubeLook look;
        look.angles = angles_;
        if (textured_ && checker_.current())
        {
            look.imageParameter = checker_.imageParameter;
            look.paletteParameter = checker_.paletteParameter;
        }
        look.backFaces = backFaces_;
        look.wireframe = wireframe_;
        look.polygonId = edgeMarking ? 8 : 0; // EDGE_COLOR 1
        look.shadowVolume = shadowVolume;
        drawRawCube(*gx, look);
    }

    void setRegisters(RawThreeDRegisters &raw)
    {
        uint16_t control = gx_control::DEFAULT;
        if (edgeMarking)
            control |= gx_control::EDGE_MARKING;
        if (antialiasing)
            control |= gx_control::ANTIALIASING;
        if (rearPlane)
            control |= gx_control::REAR_PLANE_BITMAP;
        raw.registers.control = control;
        raw.registers.edgeColors[1] = rgb15(31, 31, 0);
        raw.registers.rearPlaneOffset = REAR_PLANE_SCROLL;
        raw.swap.manualSort = shadowVolume; // the mask before the shadow
    }

    EulerAngles angles_;
    UploadedTexture3D checker_;
    UploadedRearPlane rearPlane_;
    bool textured_ = true, backFaces_ = false, wireframe_ = false, spinning_ = true;
};
