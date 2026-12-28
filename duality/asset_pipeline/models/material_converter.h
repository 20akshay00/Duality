// The material converter (docs/learning/3d.html, section 5h): materials/NAME.material.json files into
// StandardMaterial3Ds (render/3d/standard_material_3d.h). PC only: dlscene writes the generated
// materials.cpp from them (one global each); the converter itself, the editor and the PC host's
// scene loading register them while they run (RuntimeMaterials) so scenes can name them.
//
//     // materials/stone.material.json: every key optional, Godot's names
//     { "albedoColor": "#c0a080", "albedoTexture": "checker", "shadingMode": "Lambert",
//       "specular": "#404040", "emission": "#000000", "cullMode": "Back",
//       "uv1Scale": [4, 4], "uv1Offset": [0, 0], "textureRepeat": true, "fog": true,
//       "depthTestEqual": false, "depthDrawTranslucent": false, "wireframe": false, "polygonId": 0,
//       "shadowVolume": false, "outlineColor": "#00000000" }
//
// A material's name is its path under the folder without ".material.json" ("walls/stone").

#pragma once

#include "duality/render/3d/standard_material_3d.h"

#include <list>
#include <string>
#include <vector>

struct ConvertedMaterial
{
    std::string name;
    StandardMaterial3D material; // albedoTexture left null: named below
    std::string albedoTexture;   // a texture's name, or empty
    std::string albedoViewport;  // a SubViewport's name, or empty (material.albedoViewport left null)
};

// Every NAME.material.json under `root`, recursively, sorted (with '/' separators).
std::vector<std::string> findMaterialFiles(const std::string &root);
// A material's name: its path under `root` without ".material.json".
std::string materialName(const std::string &root, const std::string &path);

// One material file's text. `textureNames`: the game's textures, to check albedoTexture
// against (empty: not checked). Problems go to `errors` as "path: error: ...".
bool parseMaterial(const std::string &path, const std::string &text, const std::vector<std::string> &textureNames,
                   ConvertedMaterial &out, std::vector<std::string> &errors);
// Reads and parses one file (its name from `root`).
bool convertMaterialFile(const std::string &root, const std::string &path,
                         const std::vector<std::string> &textureNames, ConvertedMaterial &out,
                         std::vector<std::string> &errors);

// The generated materials.cpp: one StandardMaterial3D and its MaterialEntry per material.
std::string materialsToCpp(const std::vector<ConvertedMaterial> &materials);

// Materials registered while a PC program runs (StandardMaterial3D::find finds them for as
// long as this lives). Destroy it only when no node uses them.
class RuntimeMaterials
{
public:
    // Every material under `root` (files with errors skipped, their messages in `errors`).
    void load(const std::string &root, const std::vector<std::string> &textureNames, std::vector<std::string> &errors);
    void add(const ConvertedMaterial &converted);
    // Changes the one of that name in place: nodes may go on pointing at it (the editor's material
    // inspector). Its texture is looked up again at the next find(). False if there is none.
    bool replace(const ConvertedMaterial &converted);
    void clear();
    std::vector<std::string> names() const;

private:
    struct Held
    {
        std::string name;
        StandardMaterial3D material;
        std::string albedoViewport; // material.albedoViewport points into it
    };
    std::list<Held> held_; // stable addresses: the entries point into them
    std::list<MaterialEntry> entries_;
};
