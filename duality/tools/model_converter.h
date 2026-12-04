// The model converter (docs/3d.html, section 5j; docs/3d-plan.md, 3D-11): glTF 2.0 models (.glb or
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
// Meshes: triangles only (glTF strips and fans are turned into triangles; points and lines are
// left out, with a warning). Each surface is packed as the DS draws it: triangle strips where
// triangles share edges (meshoptimizer's stripifier, then split so every strip keeps its
// triangles' winding), the triangles left over as one list. A vertex sends only what changed:
// its normal, texture coordinate, then its position (Vertex16, 1.3.12). A mesh larger than 8
// units is stored divided by 2^scaleShift (render/mesh.h). One draw must fit what the DS draws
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
//       "vertexColors": true }    // false: no vertex colours, no warning
//
// Cameras, lights, skins and animations aren't converted yet (3D-14 brings skins and animation):
// a warning names them.

#pragma once

#include "duality/tools/art_converter.h"
#include "duality/tools/material_converter.h"

#include <array>
#include <cstdint>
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
    bool vertexColors = true;
};

// models/NAME.import.json beside a model.
std::string modelImportSettingsPath(const std::string &modelPath);
bool parseModelImportSettings(const std::string &text, const std::string &path, ModelImportSettings &out,
                              std::vector<std::string> &errors);

struct ConvertedSurface
{
    std::vector<uint32_t> words; // a closed block of packed commands
    int polygons = 0, vertices = 0;
    int strips = 0, stripTriangles = 0, listTriangles = 0; // how they were packed (the report)
    std::string material; // a material's name ("ship/Hull"), or empty: none
};

struct ConvertedMesh
{
    std::string name; // "ship/Hull"
    std::vector<ConvertedSurface> surfaces;
    int scaleShift = 0;
    double boundsMin[3] = {0, 0, 0}, boundsMax[3] = {0, 0, 0}; // after the import scale
    int polygons() const;
    int vertices() const;
    int words() const;
};

struct ModelReport
{
    int polygons = 0, vertices = 0; // one draw of the whole scene (every mesh node)
    int commandBytes = 0;           // every mesh's words
    int textureBytes = 0, paletteBytes = 0;
};

struct ConvertedModel
{
    std::string name;     // its path under the folder, without the extension
    std::string source;   // the file
    std::vector<ConvertedMesh> meshes;            // empty unless converted with meshes
    std::vector<ConvertedMaterial> materials;     // named "NAME/MATERIAL"
    std::vector<std::string> meshNames, textureNames;
    std::vector<BakedArt> textures;               // empty unless converted with textures (3D only)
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
