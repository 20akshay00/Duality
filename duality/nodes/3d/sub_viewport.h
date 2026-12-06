// SubViewport: a second point of view drawn into a texture (docs/learning/3d.html, section 6b). Its first
// Camera3D child sees the same world as the scene's camera; SceneStage gives it every other frame of the
// one 3D engine (Always) or one frame (Once), and a material shows the picture by naming the node
// (`albedoViewport`). The platform captures the picture into the recipe's ViewportCapture bank
// (vram_recipe.h), at the node's place among the tree's SubViewports (tree order, up to four).
//
// Cameras under a SubViewport are never the scene's camera (Camera3D::currentIn skips them).

#pragma once

#include "duality/nodes/object/node.h"

#include <cstdint>

/// When a SubViewport draws its picture.
enum class ViewportUpdateMode : uint8_t
{
    /// Never: the texture keeps its last picture.
    Disabled,
    /// On the next frame the 3D engine is free, then it becomes Disabled. Set it again to refresh.
    Once,
    /// Every other frame: the picture and the scene each change 30 times a second.
    Always,
};

DL_ENUM(ViewportUpdateMode,
        DL_ENUM_VALUE(ViewportUpdateMode, Disabled),
        DL_ENUM_VALUE(ViewportUpdateMode, Once),
        DL_ENUM_VALUE(ViewportUpdateMode, Always))

class Camera3D;

/// A second camera's picture, drawn into a texture: a TV screen, a security monitor, a mirror.
///
/// Give it a `Camera3D` child: that camera sees the same 3D world as the scene's camera, from where it
/// is. A material shows the picture by naming this node in its `albedoViewport`; the picture is 128 x 128
/// pixels, shown across the mesh's 0..1 texture coordinates.
///
///     { "name": "TvView", "type": "SubViewport", "props": { "updateMode": "Always" } },
///     { "name": "TvCamera", "type": "Camera3D", "parent": "TvView", "props": { "position": [0, 2, 4] } }
///
///     materials/tv_screen.material.json: { "albedoViewport": "TvView", "shadingMode": "Unshaded" }
///
/// The DS has one 3D engine, so the picture takes frames from the scene. Always draws it on every other
/// frame: the scene and the picture each move at 30 frames a second (the screen still shows the scene's
/// last picture in between, and 2D stays at 60). Once draws it on one frame, then the scene has every
/// frame again until the game sets Once again.
///
/// Needs the VRAM recipe "3DViewport" (project.json or the scene): without it nothing is drawn and the
/// screens show untextured. Up to 4 SubViewports in the main screen's scene; dual-screen 3D can't be
/// on at the same time. The texture shows a picture one frame old.
class SubViewport : public Node
{
    DL_NODE(SubViewport, Node)

public:
    static constexpr int MAX_VIEWPORTS = 4; // pictures in the ViewportCapture bank (vram_recipe.h)

    /// When the picture is drawn: Always (every other frame), Once (one frame, then Disabled) or Disabled.
    ViewportUpdateMode updateMode = ViewportUpdateMode::Always;

    // Wants a picture on the 3D engine's next free frame.
    bool wantsPicture() const { return updateMode != ViewportUpdateMode::Disabled; }
    // Its picture was drawn: Once becomes Disabled.
    void pictureDrawn();
    // The camera it draws from: its first Camera3D child; nullptr: none (nothing drawn).
    const Camera3D *camera() const;
};
