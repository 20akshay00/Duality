// Sprite3D (G10): 2D pixel art standing in the 3D world. The 3D renderer (nodes/servers/renderer_3d.cpp) asks
// each visible one for a WorldSprite (render/3d/world_sprite_quads.h) and draws it among the meshes: an
// opaque one at once, a see-through one with the translucent meshes, ordered by its pivot.
//
// The texture's quad form (Texture::acquireQuad) is held while the node is in the tree, as Particles3D
// holds its layers' textures.

#pragma once

#include "duality/core/color.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/render/3d/world_sprite_quads.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

/// How a Sprite3D turns to face the camera.
enum class SpriteBillboard : uint8_t
{
    /// Turns about the vertical axis only, so it stays standing when the camera looks down at it:
    /// characters on a map. The node's own turn says which way the character faces.
    Upright,
    /// Faces the camera exactly, also leaning back when the camera looks down: glows, sparkles, icons.
    /// The node's own turn says which way it faces, as for Upright.
    Full,
    /// Doesn't turn: lies in the node's own x-y plane, facing its +z. Posters, signs, flat decals.
    Fixed,
};

DL_ENUM(SpriteBillboard,
        DL_ENUM_VALUE(SpriteBillboard, Upright),
        DL_ENUM_VALUE(SpriteBillboard, Full),
        DL_ENUM_VALUE(SpriteBillboard, Fixed))

/// A picture standing in the 3D world: a frame of a texture, turned to the camera, hidden by walls in
/// front of it and smaller further away.
///
/// The node for pixel-art characters walking around a 3D map. Its position is where the picture's
/// bottom edge touches the ground (the middle of it), so a sprite placed on the floor stands on it;
/// `offset` moves the picture from there. The texture is the same art a `Sprite2D` uses: the scene file
/// names it, code picks the frame:
///
///     { "name": "Hero", "type": "Sprite3D", "parent": ".",
///       "props": { "texture": "characters/hero", "position": [2, 0, -3] } }
///
///     hero->frame = 2;                      // the texture's third frame
///     hero->rotation.y = atan2Fx(-dz, dx);  // facing along (dx, dz), as a 3D model is turned
///
/// Draw side-view art facing right. The picture always faces the camera, but the node's turn is the way the
/// character faces in the world: its +x is the art's right. Seen from the side where that points left on
/// the screen, the picture is mirrored, so from every angle it looks the way it walks. Turn the
/// node to where it walks, not `flipH`, which mirrors it whatever the camera does.
///
/// Its size is `pixelSize` metres per texel. With perspective one texel matches one screen pixel at only
/// one distance from the camera; there the art stays sharp, nearer it grows blocky, further it loses
/// pixels. `Camera3D::pixelSizeAt()` gives the size that is exact at a distance. The node's scale
/// stretches the picture too.
///
/// Each sprite is one of the 2048 polygons the DS draws a frame and about 26 words of the 3D command
/// list. Its texture's frames are in 3D texture memory while it is in the tree, shared by every sprite of
/// that texture; the screen's VRAM recipe must give 3D textures (without any, it is a white square).
/// Images imported for 3D (`"use": "both"` or `"3d"`) may be larger than a hardware sprite. Lights don't
/// shade it.
class Sprite3D : public Node3D
{
    DL_NODE(Sprite3D, Node3D)

public:
    /// Which of the texture's frames is shown (0: the first; out of range: the first).
    int frame = 0;
    /// How it turns to face the camera: Upright (about the vertical axis only), Full, or Fixed (as the
    /// node is turned).
    SpriteBillboard billboard = SpriteBillboard::Upright;
    /// Metres per texel of the picture (1/32 by default: a 32-pixel character is 1 m tall).
    /// `Camera3D::pixelSizeAt()` gives the value that shows one texel as one pixel at a distance.
    /// @range 0.001 1 0.001
    fx12 pixelSize = fx12::fromRaw(128);
    /// Moves the picture from the node's position, in texels: x to the right, y up. (0, 0): the picture's
    /// bottom edge, its middle, is at the position.
    Vector2 offset;
    /// Mirrors the picture left to right, on top of the mirroring the node's turn brings (art drawn facing
    /// left: set it once).
    bool flipH = false;
    /// Mirrors the picture top to bottom.
    bool flipV = false;
    /// Multiplies the picture's colours (white: as drawn), and its alpha makes it see-through (255:
    /// opaque, 0: not drawn). The DS has 31 levels of see-through.
    Color modulate = Color::white();
    /// 0..63. Two see-through things with the same ID don't blend over each other, so a see-through sprite
    /// vanishes in front of see-through water of its ID. The ID / 8 picks the outline colour
    /// (ScreenEnvironment's edge colours).
    /// @range 0 63
    int polygonId = 0;
    /// Whether the screen environment's fog covers it, as far away things are.
    bool fog = true;

    Sprite3D() = default;
    ~Sprite3D() override { releaseTexture(); }

    /// The image: a texture by name (art/ files, by their path without the extension, or a texture made
    /// in code).
    Texture *texture() const { return texture_; }
    void setTexture(Texture *texture);

    // For the renderer. The axes of a camera that turns but doesn't roll, for Upright: worked out once a
    // frame (`inverseRotation`: the camera's rotation, inverted; `Basis` columns).
    static BillboardAxes uprightAxes(const Basis &inverseRotation);
    // The picture's directions in the camera's view for this node's billboard mode.
    BillboardAxes axesInView(const Basis &inverseRotation, const BillboardAxes &upright) const;
    // The sprite as drawn, given the camera's turn and position. False when there is nothing to draw (no
    // texture, alpha 0).
    bool worldSprite(const Basis &inverseRotation, Vector3 cameraOrigin, const BillboardAxes &upright,
                     WorldSprite &out) const;
    // Whether the node's +x points to the camera's left, so the picture is mirrored (Upright, Full).
    bool facesCameraLeft(const Basis &inverseRotation) const;
    // See-through: drawn with the translucent meshes.
    bool translucent() const { return modulate.alpha < 255; }

protected:
    void engineEnterTree() override { acquireTexture(); }
    void engineExitTree() override { releaseTexture(); }

private:
    void acquireTexture();
    void releaseTexture();

    Texture *texture_ = nullptr;
    bool acquired_ = false; // holding the texture's quad form
};
