// The 3D renderer: walks a tree once per frame and adds its 3D nodes to the frame's geometry
// command list (docs/learning/3d.html, sections 5f and 5h). SceneStage::render() runs it for the main
// engine's tree, after process() and propagation and after any raw commands the game added
// (tree()->geometry()), before the 2D renderer (which may add sprites as quads after it).
//
// What it adds, when the tree has a camera:
//   VIEWPORT (the whole screen), the camera's projection (MTX_MODE 0, MTX_LOAD_4x4);
//   the lights: the first four visible DirectionalLight3Ds, their directions turned into the
//     camera's view on the CPU and sent with the identity matrix (so they stay fixed in the world);
//   then per visible MeshInstance3D with a mesh in view (culling below; translucent ones last, farthest
//   first), its material (meshLook below):
//     POLYGON_ATTR, DIF_AMB / SPE_EMI, TEXIMAGE_PARAM / PLTT_BASE and the texture matrix,
//     MTX_LOAD_4x3 [rotation | translation] relative to the camera (position and vector matrices),
//     MTX_SCALE    its scale times 2^scaleShift (the position matrix alone: normals keep length 1),
//     the mesh's packed commands.
// And the screen's 3D registers from its ScreenEnvironment (defaults without one): clear colour,
// fog, edge colours, antialiasing, alpha test, the toon table.
//
// Camera-relative (the 3D-2 rule): the translation is R^-1 (p - c), the camera's inverse rotation
// applied to the difference of the two global origins (exact), so every value the hardware sees
// stays the size of the distance from the camera. (R^-1 p - R^-1 c would differ only by a truncated
// step per product: the same matrix's error cancels. docs/learning/3d.html, section 5f.)
//
// Materials on the DS (StandardMaterial3D):
//   Lambert     diffuse = albedo; the hardware's ambient term is multiplied by each light's
//               colour, so the environment's ambient light goes into the emission instead:
//               emission = material emission + albedo x ambientLightColor (per mesh, on the CPU).
//   Unshaded    no lights; the albedo set as the vertex colour (DIF_AMB bit 15) and as emission
//               (a NORMAL with no lights leaves the emission).
//   Toon / Highlight  POLYGON_ATTR mode 2: the vertex red (the light level) picks a toon table
//               entry, which replaces (toon) or is added to (highlight) the colour. Lit white, so
//               the red is the light level whatever the albedo; the albedo comes from the texture,
//               or, without one, from a solid-colour texture (textures_3d::solidColour).
//               One table per screen: Toon materials take it if any is drawn, else Highlight ones;
//               the others draw as Lambert, and overbright sprites (3D-8) lose their brightening.
//   Texture coordinates: meshes store Godot's 0..1 (x 4096, 1.11.4 words); the texture matrix
//               (mode 1, TexCoord source) scales them by the texture's size and uv1Scale.

#pragma once

#include "duality/core/math/geometry/aabb.h"
#include "duality/core/math/linalg/gx_matrix.h"
#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/memory/engine_limits.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/vram_recipe.h"
#include "duality/render/3d/particles/particle_quads.h"
#include "duality/render/3d/world_sprite_quads.h"

#include <cstdint>

class GeometryList;
class MeshInstance3D;
class Node3D;
struct RotationScaleCache;
class Node;
class SubViewport;
struct StandardMaterial3D;
struct ThreeDState;

namespace renderer_3d {

// A basis as a rotation times a scale along its own axes (columns divided by their lengths).
// False when a column is zero: nothing to draw. Shear isn't represented.
bool splitRotationScale(const Basis &basis, Basis &rotation, Vector3 &scale);

// The camera's side of the view transform, worked out once per frame.
struct CameraView
{
    Basis inverseRotation; // R^-1: the camera's rotation, transposed
    Vector3 origin;        // c
};
CameraView cameraView(const Transform3D &camera);

// What a mesh's matrix is: the transform loaded (rotation and translation, camera-relative) and the
// scale applied after it. False when the node's scale is zero on an axis.
struct MeshMatrix
{
    Transform3D loaded;
    Vector3 scale;
};
bool meshMatrix(const CameraView &view, const Transform3D &mesh, int scaleShift, MeshMatrix &out);
// The same for a drawn node, with its basis split only when its transform changed (`split` is the node's).
bool meshMatrix(const CameraView &view, const Node3D &node, RotationScaleCache &split, int scaleShift, MeshMatrix &out);

// Culling (3D-17, docs/learning/phase-log.md "3D-17"): each mesh's box goes through the geometry engine's
// box test before its commands are added; a mesh wholly outside the view isn't sent. The test sees only
// the box's faces, so a box enclosing the whole view volume (the camera inside a room) tests outside:
// then one point of the view volume, on the camera's axis halfway between near and far, decides (inside
// the box: drawn). Skinned meshes aren't tested (their pose may leave the box). Without a free engine
// (platform::runGeometryTests ran false) everything is drawn.
//
// Loads the projection and GBATEK's box test setup; false: no tests this frame.
bool prepareCulling(const Projection &projection);
// After prepareCulling: whether a mesh's box (`bounds`, in the model's units) is in view. `viewPoint`: a
// point inside the view volume, in the camera's view (culling: (0, 0, -(zNear + zFar) / 2)).
bool meshInView(const AABB &bounds, int scaleShift, const MeshMatrix &matrix, Vector3 viewPoint);
// The point test alone: whether `viewPoint` (in the camera's view) lies in the box.
bool viewPointInBox(const AABB &bounds, int scaleShift, const MeshMatrix &matrix, Vector3 viewPoint);

// Picking (3D-17 part 2, docs/learning/phase-log.md "3D-17"): the same box test through a pick projection, which
// makes a few pixels around the touched point fill the view, so a box "in view" is one under the point.
// The hits are ordered by a position test of each box's centre (clip z grows with distance); a box
// enclosing the whole pick line (the camera inside it) counts as behind every other hit. Boxes, not
// triangles: a mesh's empty corners pick too (precise picking: a 3D-19 raycast).
constexpr int PICK_PIXELS = 5; // the square around the point: stylus slack
struct ViewPoint;
// `projection` narrowed to the `width` x `height` pixels centred on `screenPoint` (pixels of the 256 x 192
// screen, y down): x' = s (x - c w), as gluPickMatrix.
Projection pickProjection(const Projection &projection, Vector2 screenPoint, int width, int height);
// `screenPoint` as -1..1 across the screen, y up.
Vector2 screenToNdc(Vector2 screenPoint);
// The nearest visible MeshInstance3D (with a mesh, `layers & layers` nonzero) whose box is under
// `screenPoint`, seen from `view`; nullptr if none, or if the geometry engine wasn't free (tests didn't run).
// Skinned meshes are tested by their rest pose's box.
MeshInstance3D *pick(Node &root, const ViewPoint &view, Vector2 screenPoint, int layers);

// Translucent meshes (a material's alpha below 255, or an A3I5 / A5I3 texture) are added after the
// opaque ones, farthest first (by their origin's depth from the camera), and the frame swaps with manual
// sorting so the hardware keeps that order. Past this many in a frame, the rest are added unsorted.
// Both lists are on the stack (core/memory/engine_limits.h).
constexpr int MAX_SORTED_TRANSLUCENT = DL_SORTED_TRANSLUCENT;
// Opaque Sprite3Ds kept for one run after the walk; more are drawn each with its own BEGIN.
constexpr int MAX_OPAQUE_SPRITES = DL_OPAQUE_SPRITES_3D;

// Who has the screen's toon table this frame.
enum class ShadeTable : uint8_t
{
    None,      // no one (overbright sprites may use it in highlight mode)
    Toon,      // Toon materials: shadow / light bands
    Highlight, // Highlight materials: highlight added near full light
};

// A texture as the material's albedo, in 3D memory (or not ready: drawn untextured).
struct AlbedoTexture
{
    bool ready = false;
    uint32_t imageParameter = 0, paletteParameter = 0; // TEXIMAGE_PARAM (frame 0), PLTT_BASE
    int width = 8, height = 8; // the part 0..1 covers (the art's size)
};

// Everything one mesh's material sends.
struct MeshLook
{
    bool drawn = true; // false: fully transparent (alpha 0 without wireframe)
    GxPolygonAttributes attributes;
    uint16_t diffuse = 0, ambient = 0, specular = 0, emission = 0;
    bool diffuseAsColor = false;
    bool textured = false;
    uint32_t imageParameter = 0, paletteParameter = 0;
    GxMatrix4x4 textureMatrix;
};
// `lights`: the slots that light this mesh (bit n: slot n); `table`: the frame's; `ambient`: the
// environment's ambient light (rgb15); `solid`: the solid-colour texture for the albedo (Toon /
// Highlight without a texture; ready false if none could be made).
MeshLook meshLook(const StandardMaterial3D &material, uint8_t lights, ShadeTable table, uint16_t ambient,
                  const AlbedoTexture &texture, const AlbedoTexture &solid);

// The texture matrix for 0..1 coordinates (x 4096) on a texture `width` x `height`, with
// uv1Scale / uv1Offset.
GxMatrix4x4 textureMatrix(int width, int height, Vector2 scale, Vector2 offset);

// The toon table: Toon's two bands split at `threshold` (0..1), or Highlight's ramp from 0 at
// `threshold` to `colour` at full light.
void toonBands(uint16_t shadow, uint16_t light, fx12 threshold, uint16_t table[32]);
void highlightRamp(uint16_t colour, fx12 threshold, uint16_t table[32]);

// What the frame's 3D needs beyond its list.
struct Frame3D
{
    bool hasCamera = false;
    ShadeTable table = ShadeTable::None;
    bool wBuffer = false; // SWAP_BUFFERS' depth mode
    bool translucent = false; // translucent meshes were added: swap with manual sorting
    int culled = 0;           // meshes left out by the box test
    ParticleQuadCounts particles; // Particles3D's quads drawn (and left out) this frame
    SpriteQuadCounts sprites;     // Sprite3Ds' quads drawn (and left out) this frame
    // Outline colours drawn wrong: past the 8 groups, or in a group a plain polygonId also uses.
    int outlinesLeftOut = 0;
};

// Tooling (the editor's 3D view, 3D-12): a point of view instead of the tree's camera.
struct ViewPoint
{
    Transform3D transform;   // global; looks along its -z
    Projection projection;
    bool orthographic = false;
    fx12 zNear = fx12(1) / 10, zFar = 100; // for fog's depth range
    // 0: the whole screen. Else a SubViewport's picture: a square of this many pixels at the screen's top
    // left (where display capture takes it from), cleared opaque (a transparent texel would show through).
    int size = 0;
};

// Render-to-texture (3D-16, docs/learning/3d.html section 6b): the tree's SubViewports in tree order, the
// index being the picture's place in the ViewportCapture bank, and the texture slot that bank is.
struct ViewportTextures
{
    SubViewport *viewports[VIEWPORT_COUNT] = {};
    int count = 0;
    int textureSlot = -1; // -1: the recipe has no ViewportCapture bank (nothing drawn, materials untextured)
};
// The SubViewports under `root`, in tree order (past VIEWPORT_COUNT, left out).
ViewportTextures collectViewports(Node &root, int textureSlot);
// The texture of picture `index` in the ViewportCapture bank on texture slot `textureSlot`: Direct
// colour (captured rgb15 with its alpha bit), VIEWPORT_SIZE square.
AlbedoTexture viewportTexture(int textureSlot, int index);
// Tooling: which node each of the list's calls (meshes' surfaces) draws, by call index.
struct CallOwners
{
    const Node **nodes = nullptr;
    int capacity = 0;
};

// Adds the tree's 3D picture to `list` (nothing without a Camera3D, unless `view` is given) and
// sets the 3D registers in `out` (all but the list, the priority and, when `table` is None, the
// toon table). `view` and `owners` are for tools; the game passes neither, but a SubViewport's frame
// passes its camera as `view`. `viewports`: what materials naming a SubViewport show (nullptr: untextured).
Frame3D build(const Node &root, GeometryList &list, ThreeDState &out, const ViewPoint *view = nullptr,
              CallOwners owners = {}, const ViewportTextures *viewports = nullptr);

} // namespace renderer_3d
