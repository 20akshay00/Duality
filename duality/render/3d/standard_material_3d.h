// StandardMaterial3D: how a mesh's surface looks (docs/learning/3d.html, section 5h): its colour and
// texture, how light shades it, which faces are drawn, see-through or not, fog or not.
//
// Materials are resources, like fonts: materials/NAME.material.json files, converted by dlscene
// into the generated materials.cpp (duality/asset_pipeline/models/material_converter.h), each a global the scene
// files name:
//
//     { "albedoColor": "#c08040", "albedoTexture": "checker", "shadingMode": "Toon" }
//     "materialOverride": "stone"                     // a MeshInstance3D's property
//     StandardMaterial3D *m = StandardMaterial3D::find("stone");
//
// A resource is shared: changing one (m->albedoColor = ...) changes every mesh that uses it, as
// in Godot. A script may also keep its own (a global StandardMaterial3D in its header) and point
// a MeshInstance3D's materialOverride at it.
//
// What the DS does with each property (the renderer, nodes/servers/renderer_3d.cpp):
//   albedoColor     the diffuse colour (lit) or the vertex colour (Unshaded); its alpha the
//                   polygon's (31 levels; 0 is invisible, not wireframe: see `wireframe`)
//   albedoTexture   the texture's 3D form (Texture::acquireQuad), multiplied by the colour
//   albedoViewport  a SubViewport's name: its 128 x 128 picture instead of albedoTexture (3DViewport recipe)
//   shadingMode     Lambert: lit by the screen's DirectionalLight3Ds (up to 4) + the environment's
//                   ambient light; Unshaded: no lights; Toon: the light level picks a colour band
//                   from the ScreenEnvironment's toon colours; Highlight: lit, plus the
//                   environment's highlight colour added where the light is strongest
//   specular, emission  as the hardware's (emission adds a constant colour)
//   cullMode        Back (draw front faces), Front (back faces), Disabled (both)
//   polygonId       0..63: the edge colour (polygonId / 8, ScreenEnvironment.edgeColors); two
//                   see-through polygons with the same ID don't blend over each other
//   outlineColor    alpha 0: polygonId as it is, outlined in the environment's edgeColor. Otherwise the
//                   renderer gives the colour a group of 8 IDs (EDGE_COLOR entry; from 7 down, one per
//                   colour in the frame) and the ID is that group's, with polygonId's low 3 bits
//   shadowVolume    the mesh is a shadow volume (docs/learning/3d.html, section 5i): sent twice, its
//                   back faces as the mask (ID 0: marks where a solid surface hides them), then its
//                   front faces as the shadow, in albedoColor, on the marked pixels whose solid surface
//                   has another ID than polygonId (so the caster, with the same ID, stays lit; ID 0
//                   counts as 1, as 0 would be a mask). The mesh must be closed and convex enough that
//                   a line of sight crosses it at most twice. Opacity at most 30 of 31: a shadow
//                   polygon must be see-through, drawn after the solid ones.
//
// Limits the DS sets: a screen has one toon table, so Toon and Highlight materials and
// overbright sprites can't share a screen (Toon wins, then Highlight; the others draw plain);
// lighting replaces vertex colours (a lit material ignores them).

#pragma once

#include "duality/core/color.h"
#include "duality/core/math/linalg/vector2.h"

#include <cstdint>

class Texture;

/// How light shades a material.
enum class ShadingMode : uint8_t
{
    Unshaded,  ///< no lights: the albedo colour as it is
    Lambert,   ///< lit by the DirectionalLight3Ds and the environment's ambient light
    Toon,      ///< the light level picks one of the environment's toon colours (flat bands)
    Highlight, ///< lit, plus the environment's highlight colour where the light is strongest
};

/// Which faces of a mesh are drawn.
enum class CullMode : uint8_t
{
    Back,     ///< the front faces only (the usual)
    Front,    ///< the back faces only (the inside of a box)
    Disabled, ///< both sides
};

struct StandardMaterial3D
{
    Color albedoColor = Color::white();  // alpha: see-through (0..255, 31 steps on the DS)
    Texture *albedoTexture = nullptr;    // its 3D form, multiplied by albedoColor
    ShadingMode shadingMode = ShadingMode::Lambert;
    Color specular = Color(0);           // shine towards the viewer (black: none)
    Color emission = Color(0);           // added whatever the light
    CullMode cullMode = CullMode::Back;
    Vector2 uv1Scale{1, 1};              // texture repeats across the mesh's 0..1 coordinates
    Vector2 uv1Offset{0, 0};
    bool textureRepeat = true;           // coordinates past the edge wrap (else clamp)
    bool fog = true;                     // the environment's fog covers it
    bool depthTestEqual = false;         // drawn only where the depth equals (decals on a surface)
    bool depthDrawTranslucent = false;   // see-through pixels write depth too
    bool wireframe = false;              // edges only
    uint8_t polygonId = 0;               // 0..63
    // Render-to-texture (3D-16): the name of the SubViewport whose picture is the albedo instead of
    // albedoTexture; nullptr: none.
    const char *albedoViewport = nullptr;
    // Shadow volume (3D-18): the mesh isn't drawn but darkens, in albedoColor, the solid surfaces inside it.
    // Last, so the generated materials' positional initialisers keep working.
    bool shadowVolume = false;
    // Outline colour (3D-18): the edge marking's colour for this material; alpha 0: the environment's.
    Color outlineColor = Color(0, 0);

    // Whether the lights shade it.
    bool lit() const { return shadingMode != ShadingMode::Unshaded; }

    // Named materials (materials/*.material.json, the generated materials.cpp). nullptr if none.
    static StandardMaterial3D *find(uint32_t id); // core::hashName(name)
    static StandardMaterial3D *find(const char *name);
    // The name a material was registered under; nullptr for a script's own.
    static const char *nameOf(const StandardMaterial3D *material);
};

// A named material's entry: the generated materials.cpp makes one per file (and the editor and
// the PC host one per file they read at run time). It joins the list while it lives. The
// texture is named, found on first use (textures register themselves at start-up, in any order).
class MaterialEntry
{
public:
    MaterialEntry(const char *name, StandardMaterial3D &material, uint32_t albedoTextureId);
    MaterialEntry(const MaterialEntry &) = delete;
    MaterialEntry &operator=(const MaterialEntry &) = delete;
    ~MaterialEntry();

    static MaterialEntry *first();
    MaterialEntry *next() const { return next_; }
    const char *name() const { return name_; }
    uint32_t id() const { return id_; }
    StandardMaterial3D &material() const;

private:
    const char *name_;
    uint32_t id_;
    StandardMaterial3D *material_;
    uint32_t albedoTextureId_;
    MaterialEntry *next_ = nullptr;
};
