// The model converter (docs/learning/3d.html, section 5j; docs/3d-plan.md, 3D-11): glTF 2.0 models (.glb or
// .gltf, as Blender exports them) -> meshes, materials, 3D textures and a scene. PC only, run by
// dlscene; read with cgltf, strips made with meshoptimizer (third_party/).
//
// A game's models live under one folder (MODELDIR, default models/), searched recursively. A
// model's name is its path there without the extension, and it gives:
//
//     models/ship.glb  ->  scene "ship": a Node3D named after the file, and a Node3D or
//                          MeshInstance3D per glTF node, with its position, rotation and scale
//                          meshes "ship/MESH"        one per glTF mesh, a surface per material
//                          materials "ship/MATERIAL" StandardMaterial3Ds (in materials.cpp)
//                          textures "ship/IMAGE"     3D only (in models.cpp)
//
// Godot's way: the scene is placed in other scenes as an instance ("instance": "ship"), and a
// materials/ship/MATERIAL.material.json replaces the model's material of that name.
//
// Meshes: glTF stores triangles only (its strips and fans are turned into triangles; points and
// lines are left out, with a warning). The DS draws a four-sided face as one polygon, so pairs of
// triangles are joined back into quads (pairQuads: flat, convex, one texture mapping, one bone).
// Each surface is packed as the DS draws it: quad strips where quads share edges, the quads left
// over as one list, then the triangles left over as triangle strips (meshoptimizer's stripifier,
// then split so every strip keeps its triangles' winding) and one list. A vertex sends only what changed:
// its normal, texture coordinate, then its position (Vertex16, 1.3.12). A mesh larger than 8
// units is stored divided by 2^scaleShift (render/3d/mesh.h). One draw must fit what the DS draws
// in a frame (2048 polygons, 6144 vertices), and a mesh has at most 8 surfaces.
//
// Vertex colours (COLOR_0) are kept only on a surface whose material is unlit (Blender:
// emission shader / KHR_materials_unlit): there they replace the normals, because on the DS a
// normal sets the vertex colour from the lights. Elsewhere they're left out, with a warning.
//
// Materials: base colour (factor and texture), emission, double-sided (cull off), alpha mode
// (BLEND keeps the alpha, OPAQUE and MASK don't), unlit (Unshaded), the texture's wrap mode
// (repeat or clamp) and KHR_texture_transform (uv1Scale / uv1Offset). Colours are turned from
// glTF's linear values to the sRGB the engine stores. Metal and roughness have no DS equivalent.
//
// Textures: PNG images (inside a .glb, beside a .gltf, or as data: URIs); JPEG is refused (export
// PNG). Each is resampled to powers of two no larger than maxTextureSize (the 0..1 coordinates
// still cover the whole image), then baked by the 3D texture converter (texture_3d_converter.h).
//
// Import settings: models/NAME.import.json beside the model, every key optional:
//
//     { "scale": 1.0,             // multiplies positions (a model made in centimetres: 0.01)
//       "upAxis": "Y",            // "Z" for exporters that didn't turn Z-up into glTF's Y-up
//       "normals": "file",        // "file" (smooth if missing), "smooth" or "flat"
//       "exclude": ["Camera"],    // glTF nodes left out, with their children
//       "maxTextureSize": 128,    // 8 .. 1024
//       "format3d": "Compressed4x4", // every texture's 3D format (as art's import settings; default: chosen
//                                 // from its colours, texture_3d_converter.h); Compressed4x4 needs a
//                                 // recipe with texture slot 1 (3DBigTextures, 3DAllVram)
//       "textures": { "tuft": { "format3d": "Palette16", "maxTextureSize": 64 } },
//                                 // one texture's own format3d / maxTextureSize, by the image's name
//                                 // as the glTF file holds it (Blender's image name; else the file's)
//       "vertexColors": true,     // false: no vertex colours, no warning
//       "quads": true,            // false: triangles stay triangles (if a model's quads look wrong)
//       "animationFps": 15,       // animation samples a second, 1 .. 60
//       "playOnce": ["Jump"],     // animations that don't loop (the others do)
//       "markers": { "CastStart": { "Fire": 0.4 } } } // named moments, seconds from an animation's start:
//                                 // AnimationPlayer::markerReached (Blender's glTF export drops its markers)
//
// Skins and animations (3D-14, render/3d/bone_pose.h): a model's one glTF skin becomes a skeleton
// "NAME/ARMATURE" (at most 30 bones), and its scene a Skeleton3D holding the skinned meshes, with
// an AnimationPlayer beside it when there are animations ("NAME/ACTION", sampled at animationFps,
// every bone's pose in the model's space). Each vertex follows its heaviest bone (one warning
// counts those that had several) and is stored in that bone's space; a bone's scale is the rest
// pose's (animated scale is left out, with a warning). Bones aren't nodes: objects parented to
// bones are left out for now, with a warning. Morph targets aren't converted.
//
// Cameras and lights aren't converted: a warning names them.

#pragma once

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/models/collision_mesh_builder.h"
#include "duality/asset_pipeline/models/material_converter.h"
#include "duality/asset_pipeline/project/asset_costs.h"
#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/platform/three_d/texel_format.h"
#include "duality/render/3d/bone_pose.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct ModelImportSettings
{
    enum class Normals { File, Smooth, Flat };
    double scale = 1.0;
    bool zUp = false;
    Normals normals = Normals::File;
    std::vector<std::string> exclude;
    int maxTextureSize = 256;
    std::optional<TexelFormat> format3d; // every texture's; nullopt: chosen from its colours
    struct TextureSetting // one texture's own settings, over the model-wide ones
    {
        std::optional<int> maxTextureSize;
        std::optional<TexelFormat> format3d;
    };
    std::map<std::string, TextureSetting> textures; // by the image's name in the glTF file
    bool vertexColors = true;
    bool quads = true; // pair triangles into quads (pairQuads)
    int animationFps = 15;
    std::vector<std::string> playOnce; // animations that don't loop
    CollisionBodySize collisionBody;   // what the collision meshes' density check assumes walks on them
    struct MarkerSetting
    {
        std::string name;
        double seconds = 0;
    };
    std::map<std::string, std::vector<MarkerSetting>> markers; // by animation name
};

// models/NAME.import.json beside a model.
std::string modelImportSettingsPath(const std::string &modelPath);
bool parseModelImportSettings(const std::string &text, const std::string &path, ModelImportSettings &out,
                              std::vector<std::string> &errors);

struct ConvertedSurface
{
    std::vector<uint32_t> words; // a closed block of packed commands
    int polygons = 0, vertices = 0;
    int quadStrips = 0, stripQuads = 0, listQuads = 0;     // how they were packed (the report)
    int strips = 0, stripTriangles = 0, listTriangles = 0;
    std::string material; // a material's name ("ship/Hull"), or empty: none
};

struct ConvertedMesh
{
    std::string name; // "ship/Hull"
    std::vector<ConvertedSurface> surfaces;
    int scaleShift = 0;
    double boundsMin[3] = {0, 0, 0}, boundsMax[3] = {0, 0, 0}; // after the import scale
    int boneCount = 0; // skinned: its skeleton's bones (render/3d/mesh.h)
    int polygons() const;
    int vertices() const;
    int words() const;
};

struct ConvertedSkeleton
{
    std::string name; // "walker/Armature"
    std::vector<std::string> boneNames;
    std::vector<int> parents; // -1: a root
    std::vector<BonePose> rest;
    int scaleShift = 0;
};

struct ConvertedAnimation
{
    std::string name;     // "walker/Walk"
    std::string skeleton; // the ConvertedSkeleton's name
    int boneCount = 0, frameCount = 0, fps = 0;
    bool loop = true;
    std::vector<BonePose> poses; // frameCount x boneCount
    struct Marker
    {
        std::string name;
        int32_t frameRaw = 0; // fx12 raw, in samples (AnimationMarker::frame)
    };
    std::vector<Marker> markers; // in time order
};

struct ModelReport
{
    int polygons = 0, vertices = 0; // one draw of the whole scene (every mesh node)
    int commandBytes = 0;           // every mesh's words
    int textureBytes = 0, paletteBytes = 0;
    int bones = 0, animations = 0, animationBytes = 0;
    int collisionBytes = 0; // every collision mesh's data
    int collisionTrianglesNearABody = 0; // the most any mesh hands one body (mostTrianglesNearABody)
};

struct ConvertedModel
{
    std::string name;     // its path under the folder, without the extension
    std::string source;   // the file
    std::vector<ConvertedMesh> meshes;            // empty unless converted with meshes
    std::vector<ConvertedMaterial> materials;     // named "NAME/MATERIAL"
    std::vector<std::string> meshNames, textureNames;
    std::vector<BakedArt> textures;               // empty unless converted with textures (3D only)
    std::vector<ConvertedSkeleton> skeletons;     // empty unless converted with meshes; at most one
    std::vector<ConvertedAnimation> animations;   // likewise
    std::vector<ConvertedCollisionMesh> collisionMeshes; // "...-col" / "...-colonly" nodes'; with meshes
    std::vector<std::string> collisionMeshNames;         // always
    std::string sceneJson;                        // the model's scene, as a scene file's text
    ModelReport report;
};

// What to make: the scene, the names and the materials always (they need only the glTF's JSON);
// the meshes and textures when asked (the build), not for a tool that only lists names.
enum class ModelParts { Names, Meshes, All };

// Every .glb and .gltf under `root`, recursively, sorted (with '/' separators).
std::vector<std::string> findModelFiles(const std::string &root);
// A model's name: its path under `root` without the extension.
std::string modelName(const std::string &root, const std::string &path);

// One model from memory (`path` for messages and for a .gltf's neighbouring files). Problems go to
// `errors` as "path: error: ..."; things left out to `warnings`.
bool convertModel(const void *data, size_t size, const std::string &name, const std::string &path,
                  const ModelImportSettings &settings, ModelParts parts, ConvertedModel &out,
                  std::vector<std::string> &errors, std::vector<std::string> &warnings);
// Reads the file and its import settings, then converts it.
bool convertModelFile(const std::string &root, const std::string &path, ModelParts parts, ConvertedModel &out,
                      std::vector<std::string> &errors, std::vector<std::string> &warnings);
// Every model under `root` (files with errors skipped, their messages in `errors`).
std::vector<ConvertedModel> convertModelFolder(const std::string &root, ModelParts parts,
                                               std::vector<std::string> &errors, std::vector<std::string> &warnings);

// The generated models.cpp: every model's textures (artToCpp) and meshes, each with its MeshEntry.
std::string modelsToCpp(const std::vector<ConvertedModel> &models);
// One line on what a model costs the DS ("models/ship.glb: 412 polygons, ...").
std::string modelReportLine(const ConvertedModel &model);

// The materials a build uses: the files' (materials/), and the models' that no file replaces.
std::vector<ConvertedMaterial> mergeMaterials(const std::vector<ConvertedMaterial> &files,
                                              const std::vector<ConvertedModel> &models);
// The textures a material may name: the art folder's (none for an empty `artRoot`), the game's own
// (procedural) ones and the models'.
std::vector<std::string> materialTextureNames(const std::string &artRoot, const std::vector<ConvertedModel> &models);

// The model run: every model under `root` into the generated models.cpp (meshes and their 3D
// textures). A texture name the art folder or the game's code already uses is an error. Each model's
// DS cost goes into `report`, and its meshes' and textures' sizes into `costs` (for the scene run's
// budgets: dlscene writes them beside models.cpp).
GeneratedCpp makeModelsCpp(const std::string &root, const std::string &artRoot, AssetCosts *costs = nullptr);
// The models' meshes (polygons, vertices, surface materials) and 3D textures as uploaded.
AssetCosts modelCosts(const std::vector<ConvertedModel> &models);
// The material run: the files under `materialRoot` and the models' own materials (mergeMaterials) into
// the generated materials.cpp. The models' problems are the model run's to report.
GeneratedCpp makeMaterialsCpp(const std::string &materialRoot, const std::string &artRoot,
                              const std::string &modelRoot);

// --- Parts, exposed for the tests ---

// glTF's linear colour channel (0..1) -> the 0..255 sRGB the engine stores.
int linearToSrgb8(double linear);
// A rotation matrix (rows) -> Godot's YXZ Euler angles, in degrees (euler_angles.h).
std::array<double, 3> eulerYxzDegrees(const double rows[3][3]);
// Triangles (three indices each, counter-clockwise) -> runs the DS draws: strips of indices whose
// triangles, read the hardware's way (0-1-2, 2-1-3, 2-3-4, ...), are the given ones with the same
// winding; the triangles no strip took, as a list.
struct StripRuns
{
    std::vector<std::vector<uint32_t>> strips;
    std::vector<uint32_t> triangles;
};
StripRuns makeStrips(const std::vector<uint32_t> &triangles, size_t vertexCount);

// What pairQuads needs to know of a vertex: where it is, its texture coordinate, its bone.
struct QuadCornerInfo
{
    std::array<double, 3> position{};
    std::array<double, 2> uv{};
    int bone = 0;
};
// Triangles (three indices each, counter-clockwise) -> quads (four indices each, counter-clockwise)
// and the triangles left over, in their order. Two triangles become a quad when they share an edge
// (the same two vertices, so the same texture coordinates and colours along it), bend by at most
// MAX_QUAD_BEND_DEGREES there (the DS draws a quad as one flat polygon), make a strictly convex
// quadrilateral (a concave one is filled wrongly), have one texture mapping across both (else the
// texture bends along the diagonal) and follow one bone (else animation bends the quad).
// Greedy: the triangles that come one after the other in the file first (an exporter writes a quad
// as two such), then the flattest.
constexpr double MAX_QUAD_BEND_DEGREES = 2.0;
struct QuadPairing
{
    std::vector<uint32_t> quads;
    std::vector<uint32_t> triangles;
};
QuadPairing pairQuads(const std::vector<uint32_t> &triangles, const std::vector<QuadCornerInfo> &vertices);

// Quads (four indices each, counter-clockwise) -> runs the DS draws: quad strips (read the hardware's
// way: quad k = v[2k], v[2k+1], v[2k+3], v[2k+2]) where quads share an edge, the quads no strip took
// as a list. A strip of n quads sends 2n + 2 vertices, a list 4n.
struct QuadRuns
{
    std::vector<std::vector<uint32_t>> strips;
    std::vector<uint32_t> quads;
};
QuadRuns makeQuadStrips(const std::vector<uint32_t> &quads);
