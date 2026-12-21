// Tests for the model converter (duality/asset_pipeline/models/model_converter.h): glTF files made here in memory
// (their buffers as data: URIs) -> strips that keep every triangle and its winding, triangles paired
// into quads (and the pairs that must stay triangles), quad strips, surfaces per
// material, the scale shift, materials, PNG textures, the scene (names, rotations, the converter
// accepts it), the errors with reasons, the import settings and models.cpp; skins and animations
// (3D-14), down to a skinned bar bending on the PC's geometry engine under an AnimationPlayer.

#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/core/hash.h"
#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/skeleton/skeleton3d.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/render/3d/animation_data.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/skeleton_data.h"
#include "tests/check.h"

#include "third_party/lodepng/lodepng.h"
#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace {

using json = nlohmann::json;

std::string base64(const std::vector<uint8_t> &bytes)
{
    static const char *const DIGITS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < bytes.size(); i += 3)
    {
        const uint32_t n = uint32_t(bytes[i]) << 16 | (i + 1 < bytes.size() ? uint32_t(bytes[i + 1]) << 8 : 0) |
                           (i + 2 < bytes.size() ? uint32_t(bytes[i + 2]) : 0);
        out += DIGITS[(n >> 18) & 63];
        out += DIGITS[(n >> 12) & 63];
        out += i + 1 < bytes.size() ? DIGITS[(n >> 6) & 63] : '=';
        out += i + 2 < bytes.size() ? DIGITS[n & 63] : '=';
    }
    return out;
}

// A glTF file being made: primitives' data go into one buffer.
struct Gltf
{
    json doc = json{{"asset", {{"version", "2.0"}}}, {"scenes", json::array({json{{"nodes", json::array()}}})},
                    {"scene", 0}, {"nodes", json::array()}, {"meshes", json::array()},
                    {"accessors", json::array()}, {"bufferViews", json::array()}};
    std::vector<uint8_t> buffer;

    int addFloats(const std::vector<float> &values, int components)
    {
        const size_t offset = buffer.size();
        buffer.resize(offset + values.size() * 4);
        std::memcpy(buffer.data() + offset, values.data(), values.size() * 4);
        doc["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", offset}, {"byteLength", values.size() * 4}});
        static const char *const TYPES[] = {"", "SCALAR", "VEC2", "VEC3", "VEC4"};
        json accessor = {{"bufferView", doc["bufferViews"].size() - 1}, {"componentType", 5126},
                         {"count", values.size() / components}, {"type", components == 16 ? "MAT4" : TYPES[components]}};
        if (components == 3 || components == 1) // positions and animation times need their bounds
        {
            const size_t n = size_t(components);
            std::vector<float> lo(n, 1e30f), hi(n, -1e30f);
            for (size_t i = 0; i < values.size(); i++)
            {
                lo[i % n] = std::min(lo[i % n], values[i]);
                hi[i % n] = std::max(hi[i % n], values[i]);
            }
            accessor["min"] = lo;
            accessor["max"] = hi;
        }
        doc["accessors"].push_back(accessor);
        return int(doc["accessors"].size() - 1);
    }
    // Four unsigned shorts a vertex: JOINTS_0.
    int addJoints(const std::vector<uint16_t> &joints)
    {
        const size_t offset = buffer.size();
        buffer.resize(offset + joints.size() * 2);
        std::memcpy(buffer.data() + offset, joints.data(), joints.size() * 2);
        doc["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", offset}, {"byteLength", joints.size() * 2}});
        doc["accessors"].push_back({{"bufferView", doc["bufferViews"].size() - 1}, {"componentType", 5123},
                                    {"count", joints.size() / 4}, {"type", "VEC4"}});
        return int(doc["accessors"].size() - 1);
    }
    int addIndices(const std::vector<uint16_t> &indices)
    {
        const size_t offset = buffer.size();
        buffer.resize(offset + (indices.size() * 2 + 3) / 4 * 4);
        std::memcpy(buffer.data() + offset, indices.data(), indices.size() * 2);
        doc["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", offset}, {"byteLength", indices.size() * 2}});
        doc["accessors"].push_back({{"bufferView", doc["bufferViews"].size() - 1}, {"componentType", 5123},
                                    {"count", indices.size()}, {"type", "SCALAR"}});
        return int(doc["accessors"].size() - 1);
    }
    // A primitive: positions (x, y, z each), triangles, optional normals / UVs, a material index (-1: none).
    json primitive(const std::vector<float> &positions, const std::vector<uint16_t> &indices, int material = -1,
                   const std::vector<float> &normals = {}, const std::vector<float> &uvs = {})
    {
        json p = {{"attributes", {{"POSITION", addFloats(positions, 3)}}}, {"indices", addIndices(indices)}};
        if (!normals.empty())
            p["attributes"]["NORMAL"] = addFloats(normals, 3);
        if (!uvs.empty())
            p["attributes"]["TEXCOORD_0"] = addFloats(uvs, 2);
        if (material >= 0)
            p["material"] = material;
        return p;
    }
    int mesh(const std::string &name, const json &primitives)
    {
        doc["meshes"].push_back({{"name", name}, {"primitives", primitives}});
        return int(doc["meshes"].size() - 1);
    }
    int node(json n, int parent = -1)
    {
        doc["nodes"].push_back(n);
        const int index = int(doc["nodes"].size() - 1);
        if (parent < 0)
            doc["scenes"][0]["nodes"].push_back(index);
        else
            doc["nodes"][parent]["children"].push_back(index);
        return index;
    }
    std::string text()
    {
        json d = doc;
        d["buffers"] = json::array({{{"byteLength", buffer.size()},
                                     {"uri", "data:application/octet-stream;base64," + base64(buffer)}}});
        return d.dump();
    }
};

struct Result
{
    bool ok = false;
    ConvertedModel model;
    std::vector<std::string> errors, warnings;
};

Result convert(Gltf &g, const ModelImportSettings &settings = {}, ModelParts parts = ModelParts::All)
{
    Result r;
    const std::string text = g.text();
    r.ok = convertModel(text.data(), text.size(), "m", "models/m.gltf", settings, parts, r.model, r.errors, r.warnings);
    return r;
}

bool mentions(const std::vector<std::string> &messages, const std::string &part)
{
    for (const std::string &m : messages)
        if (m.find(part) != std::string::npos)
            return true;
    return false;
}

// A unit square in the xy plane, facing +z: two triangles sharing an edge.
const std::vector<float> SQUARE = {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0};
const std::vector<uint16_t> SQUARE_TRIANGLES = {0, 1, 2, 0, 2, 3};

// A grid of n x n squares (n + 1 squared vertices), counter-clockwise from +z.
void grid(int n, std::vector<float> &positions, std::vector<uint32_t> &triangles)
{
    for (int y = 0; y <= n; y++)
        for (int x = 0; x <= n; x++)
            positions.insert(positions.end(), {float(x), float(y), 0});
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
        {
            const uint32_t a = uint32_t(y * (n + 1) + x), b = a + 1, c = a + uint32_t(n) + 2, d = a + uint32_t(n) + 1;
            triangles.insert(triangles.end(), {a, b, c, a, c, d});
        }
}

// A triangle turned so its smallest index comes first (same winding, comparable).
std::array<uint32_t, 3> canonical(uint32_t a, uint32_t b, uint32_t c)
{
    if (b < a && b < c)
        return {b, c, a};
    if (c < a && c < b)
        return {c, a, b};
    return {a, b, c};
}

} // namespace

TEST(model_strips_keep_every_triangle_and_its_winding)
{
    std::vector<float> positions;
    std::vector<uint32_t> triangles;
    grid(6, positions, triangles);
    const StripRuns runs = makeStrips(triangles, positions.size() / 3);

    std::multiset<std::array<uint32_t, 3>> want, got;
    for (size_t i = 0; i < triangles.size(); i += 3)
        want.insert(canonical(triangles[i], triangles[i + 1], triangles[i + 2]));
    size_t sent = runs.triangles.size();
    for (const auto &s : runs.strips) // read the DS's way: 0-1-2, 2-1-3, 2-3-4, ...
    {
        sent += s.size();
        for (size_t k = 0; k + 2 < s.size(); k++)
            got.insert(k % 2 == 0 ? canonical(s[k], s[k + 1], s[k + 2]) : canonical(s[k + 1], s[k], s[k + 2]));
    }
    for (size_t i = 0; i < runs.triangles.size(); i += 3)
        got.insert(canonical(runs.triangles[i], runs.triangles[i + 1], runs.triangles[i + 2]));
    CHECK(got == want);
    CHECK(sent < triangles.size() * 2 / 3); // well under three vertices a triangle
}

TEST(model_quad_strips_keep_every_quad_and_its_winding)
{
    std::vector<float> positions;
    std::vector<uint32_t> triangles;
    grid(6, positions, triangles);
    std::vector<QuadCornerInfo> vertices(positions.size() / 3);
    for (size_t i = 0; i < vertices.size(); i++)
        vertices[i] = {{positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]}, {positions[i * 3] / 8, 0}, 0};
    const QuadPairing pairing = pairQuads(triangles, vertices);
    CHECK(pairing.quads.size() == 36 * 4 && pairing.triangles.empty());

    // A quad turned so its smallest index comes first.
    auto turned = [](std::array<uint32_t, 4> q) {
        std::rotate(q.begin(), std::min_element(q.begin(), q.end()), q.end());
        return q;
    };
    const QuadRuns runs = makeQuadStrips(pairing.quads);
    std::multiset<std::array<uint32_t, 4>> want, got;
    for (size_t i = 0; i < pairing.quads.size(); i += 4)
        want.insert(turned({pairing.quads[i], pairing.quads[i + 1], pairing.quads[i + 2], pairing.quads[i + 3]}));
    size_t sent = runs.quads.size();
    for (const auto &s : runs.strips) // read the DS's way: quad k = v[2k], v[2k+1], v[2k+3], v[2k+2]
    {
        sent += s.size();
        for (size_t k = 0; 2 * k + 3 < s.size(); k++)
            got.insert(turned({s[2 * k], s[2 * k + 1], s[2 * k + 3], s[2 * k + 2]}));
    }
    for (size_t i = 0; i < runs.quads.size(); i += 4)
        got.insert(turned({runs.quads[i], runs.quads[i + 1], runs.quads[i + 2], runs.quads[i + 3]}));
    CHECK(got == want);
    CHECK(runs.strips.size() == 6 && runs.quads.empty() && sent == 6 * 14); // a strip a row: 2n + 2 vertices
}

TEST(model_bent_concave_remapped_and_two_bone_pairs_stay_triangles)
{
    // Square a, b, c, d (0..3) as two triangles; d (3) is moved to make each case.
    auto pairs = [](QuadCornerInfo d, double cUv = 1, int cBone = 0) {
        std::vector<QuadCornerInfo> v = {{{0, 0, 0}, {0, 0}, 0}, {{1, 0, 0}, {1, 0}, 0}, {{1, 1, 0}, {1, cUv}, cBone}, d};
        return pairQuads({0, 1, 2, 0, 2, 3}, v).quads.size() / 4;
    };
    CHECK(pairs({{0, 1, 0}, {0, 1}, 0}) == 1);         // flat
    CHECK(pairs({{0, 1, 0.01}, {0, 1}, 0}) == 1);      // bent 0.8 degrees: within MAX_QUAD_BEND_DEGREES
    CHECK(pairs({{0, 1, 0.1}, {0, 1}, 0}) == 0);       // bent 8 degrees
    CHECK(pairs({{1.5, 2, 0}, {1.5, 2}, 0}) == 0);     // concave at c (an arrowhead)
    CHECK(pairs({{0, 1, 0}, {0.1, 1}, 0}) == 0);       // d's texture coordinate off the mapping
    CHECK(pairs({{0, 1, 0}, {0, 1}, 0}, 0.5) == 0);    // c's: the texture would bend along the diagonal
    CHECK(pairs({{0, 1, 0}, {0, 1}, 0}, 1, 1) == 0);   // c follows another bone
    CHECK(pairs({{0, 1, 0}, {0, 1}, 1}, 1, 1) == 0);   // two of four follow another bone
}

TEST(model_cube_becomes_six_quads_and_a_texture_seam_stays_triangles)
{
    // A cube as an exporter writes it: each face two triangles, one after the other.
    const std::vector<float> cube = {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1};
    const std::vector<uint16_t> faces = {
        0, 3, 2, 0, 2, 1, // back (-z)
        4, 5, 6, 4, 6, 7, // front (+z)
        0, 1, 5, 0, 5, 4, // bottom (-y)
        3, 7, 6, 3, 6, 2, // top (+y)
        0, 4, 7, 0, 7, 3, // left (-x)
        1, 2, 6, 1, 6, 5, // right (+x)
    };
    auto surface = [](Gltf &g, ModelImportSettings s = {}) {
        Result r = convert(g, s);
        return r.ok ? r.model.meshes[0].surfaces[0] : ConvertedSurface{};
    };
    Gltf g;
    g.node({{"name", "Box"}, {"mesh", g.mesh("Box", json::array({g.primitive(cube, faces)}))}});
    const ConvertedSurface box = surface(g);
    CHECK(box.polygons == 6 && box.stripQuads + box.listQuads == 6 && box.strips == 0 && box.listTriangles == 0);
    CHECK(box.quadStrips == 1 && box.stripQuads == 4 && box.listQuads == 2); // round the sides, then the lids

    ModelImportSettings off;
    off.quads = false;
    CHECK(surface(g, off).polygons == 12);

    // A square whose two triangles meet along a texture seam: the edge's vertices have other
    // coordinates in each triangle, so they are other vertices and the triangles share no edge.
    const std::vector<float> square = {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0};
    const std::vector<float> uvs = {0, 0, 0.5f, 0, 0.5f, 0.5f, 0.5f, 0.5f, 1, 1, 0.5f, 1};
    Gltf seam;
    seam.node({{"name", "Seam"},
               {"mesh", seam.mesh("Seam", json::array({seam.primitive(square, {0, 1, 2, 3, 4, 5}, -1, {}, uvs)}))}});
    CHECK(surface(seam).polygons == 2);
}

TEST(model_square_becomes_one_quad_in_a_scene)
{
    Gltf g;
    const int mesh = g.mesh("Quad.001", json::array({g.primitive(SQUARE, SQUARE_TRIANGLES)}));
    g.node({{"name", "Body"}, {"mesh", mesh}, {"translation", {1, 2, 3}}});
    Result r = convert(g);
    CHECK(r.ok && r.errors.empty());
    CHECK(r.model.meshes.size() == 1);
    const ConvertedMesh &m = r.model.meshes[0];
    CHECK(m.name == "m/Quad_001" && m.surfaces.size() == 1 && m.scaleShift == 0);
    const ConvertedSurface &s = m.surfaces[0];
    CHECK(s.polygons == 1 && s.vertices == 4 && s.listQuads == 1 && s.strips == 0 && s.listTriangles == 0);
    CHECK(s.material.empty());
    // One normal (+z, shared), four vertices, Begin and End: two group headers, Begin's and the
    // normal's parameter, 4 x Vertex16's two, and the closing dummy word (End has none).
    CHECK(s.words.size() == 2 + 1 + 1 + 4 * 2 + 1);
    CHECK(m.boundsMin[0] == 0 && m.boundsMax[1] == 1);

    json scene = json::parse(r.model.sceneJson, nullptr, true, true);
    CHECK(scene["nodes"].size() == 2);
    CHECK(scene["nodes"][0]["name"] == "M" && scene["nodes"][0]["type"] == "Node3D");
    CHECK(scene["nodes"][1]["name"] == "Body" && scene["nodes"][1]["type"] == "MeshInstance3D");
    CHECK(scene["nodes"][1]["parent"] == "." && scene["nodes"][1]["props"]["mesh"] == "m/Quad_001");
    CHECK(scene["nodes"][1]["props"]["position"] == json::array({1.0, 2.0, 3.0}));
    CHECK(r.model.report.polygons == 1 && r.model.report.vertices == 4);

    // The scene converter takes it once the mesh is registered.
    MeshSurface surface{s.words.data(), int(s.words.size()), s.polygons, s.vertices, 0};
    Mesh registered{m.name.c_str(), core::hashName(m.name.c_str()), &surface, 1, s.polygons, s.vertices, 0, AABB{}};
    MeshEntry entry(registered);
    CHECK(Mesh::find("m/Quad_001") == &registered);
    CHECK(convertScene(r.model.sceneJson).ok());
}

TEST(model_surfaces_per_material_and_materials_converted)
{
    Gltf g;
    g.doc["materials"] = json::array(
        {{{"name", "Paint"}, {"pbrMetallicRoughness", {{"baseColorFactor", {0.5, 1, 0, 0.5}}}}, {"doubleSided", true},
          {"alphaMode", "BLEND"}},
         {{"name", "Glow"}, {"extensions", {{"KHR_materials_unlit", json::object()}}}, {"emissiveFactor", {1, 0, 0}}}});
    const std::vector<float> other = {0, 0, 1, 1, 0, 1, 1, 1, 1};
    const int mesh = g.mesh("Car", json::array({g.primitive(SQUARE, SQUARE_TRIANGLES, 0), g.primitive(other, {0, 1, 2}, 1)}));
    g.node({{"name", "Car"}, {"mesh", mesh}});
    g.node({{"name", "Car"}, {"mesh", mesh}}); // the same mesh twice: one Mesh, two nodes
    Result r = convert(g);
    CHECK(r.ok);
    CHECK(r.model.meshes.size() == 1 && r.model.meshes[0].surfaces.size() == 2);
    CHECK(r.model.meshes[0].surfaces[0].material == "m/Paint" && r.model.meshes[0].surfaces[1].material == "m/Glow");
    CHECK(r.model.materials.size() == 2);
    const StandardMaterial3D &paint = r.model.materials[0].material, &glow = r.model.materials[1].material;
    CHECK(paint.cullMode == CullMode::Disabled && paint.shadingMode == ShadingMode::Lambert);
    CHECK(paint.albedoColor.alpha == 128);
    CHECK(paint.albedoColor.red() == 23 && paint.albedoColor.green() == 31 && paint.albedoColor.blue() == 0); // 0.5 -> 188
    CHECK(glow.shadingMode == ShadingMode::Unshaded && glow.cullMode == CullMode::Back);
    CHECK(glow.emission.red() == 31 && glow.emission.green() == 0);
    CHECK(r.model.report.polygons == 4); // both nodes: a quad and a triangle each

    json scene = json::parse(r.model.sceneJson, nullptr, true, true);
    CHECK(scene["nodes"][1]["name"] == "Car" && scene["nodes"][2]["name"] == "Car_2");

    // A material file of the same name replaces the model's.
    ConvertedMaterial file;
    file.name = "m/Paint";
    file.material.shadingMode = ShadingMode::Toon;
    const std::vector<ConvertedMaterial> merged = mergeMaterials({file}, {r.model});
    CHECK(merged.size() == 2 && merged[0].material.shadingMode == ShadingMode::Toon && merged[1].name == "m/Glow");
}

TEST(model_large_meshes_are_shifted_and_names_only_skips_buffers)
{
    Gltf g;
    std::vector<float> big = SQUARE;
    for (float &v : big)
        v *= 20; // 20 units: / 4 fits under 8
    const int mesh = g.mesh("Hall", json::array({g.primitive(big, SQUARE_TRIANGLES)}));
    g.node({{"name", "Hall"}, {"mesh", mesh}});
    Result r = convert(g);
    CHECK(r.ok && r.model.meshes[0].scaleShift == 2);
    // A vertex at 20 is stored as 5.0 (1.3.12): the last vertex word holds 20 * 4096 / 4.
    ModelImportSettings half;
    half.scale = 0.5;
    Result s = convert(g, half);
    CHECK(s.ok && s.model.meshes[0].scaleShift == 1 && s.model.meshes[0].boundsMax[0] == 10);

    Result names = convert(g, {}, ModelParts::Names);
    CHECK(names.ok && names.model.meshes.empty() && names.model.meshNames == std::vector<std::string>{"m/Hall"});
    CHECK(names.model.sceneJson.find("\"m/Hall\"") != std::string::npos);
}

TEST(model_rotations_become_yxz_degrees)
{
    // Ry(30) Rx(20) Rz(10) multiplied out, then read back.
    const double d = 3.14159265358979323846 / 180;
    const double x = 20 * d, y = 30 * d, z = 10 * d;
    const double ry[3][3] = {{std::cos(y), 0, std::sin(y)}, {0, 1, 0}, {-std::sin(y), 0, std::cos(y)}};
    const double rx[3][3] = {{1, 0, 0}, {0, std::cos(x), -std::sin(x)}, {0, std::sin(x), std::cos(x)}};
    const double rz[3][3] = {{std::cos(z), -std::sin(z), 0}, {std::sin(z), std::cos(z), 0}, {0, 0, 1}};
    double t[3][3] = {}, r[3][3] = {};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            for (int k = 0; k < 3; k++)
                t[i][j] += rx[i][k] * rz[k][j];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            for (int k = 0; k < 3; k++)
                r[i][j] += ry[i][k] * t[k][j];
    const std::array<double, 3> e = eulerYxzDegrees(r);
    CHECK(std::abs(e[0] - 20) < 1e-9 && std::abs(e[1] - 30) < 1e-9 && std::abs(e[2] - 10) < 1e-9);

    // A glTF quaternion: 90 degrees about y.
    Gltf g;
    g.node({{"name", "Turned"}, {"rotation", {0, std::sqrt(0.5), 0, std::sqrt(0.5)}}});
    Result res = convert(g);
    json scene = json::parse(res.model.sceneJson, nullptr, true, true);
    CHECK(scene["nodes"][1]["type"] == "Node3D" && scene["nodes"][1]["props"]["rotation"] == json::array({0.0, 90.0, 0.0}));

    // Z up: a root node turned a quarter about x.
    ModelImportSettings zUp;
    zUp.zUp = true;
    Gltf h;
    h.node({{"name", "Lying"}, {"translation", {0, 0, 5}}});
    Result lying = convert(h, zUp);
    scene = json::parse(lying.model.sceneJson, nullptr, true, true);
    CHECK(scene["nodes"][1]["props"]["position"] == json::array({0.0, 5.0, 0.0}));
    CHECK(scene["nodes"][1]["props"]["rotation"] == json::array({-90.0, 0.0, 0.0}));
}

TEST(model_png_textures_resampled_and_jpeg_refused)
{
    std::vector<unsigned char> pixels(20 * 12 * 4, 255), png;
    CHECK(lodepng::encode(png, pixels, 20, 12) == 0);
    Gltf g;
    g.doc["images"] = json::array({{{"name", "Wood Grain"}, {"uri", "data:image/png;base64," + base64(png)}}});
    g.doc["textures"] = json::array({{{"source", 0}}});
    g.doc["materials"] = json::array({{{"name", "Wood"}, {"pbrMetallicRoughness", {{"baseColorTexture", {{"index", 0}}}}}}});
    const std::vector<float> uvs = {0, 1, 1, 1, 1, 0, 0, 0};
    const int mesh = g.mesh("Crate", json::array({g.primitive(SQUARE, SQUARE_TRIANGLES, 0, {}, uvs)}));
    g.node({{"name", "Crate"}, {"mesh", mesh}});
    Result r = convert(g);
    CHECK(r.ok);
    CHECK(r.model.textures.size() == 1 && r.model.textureNames == std::vector<std::string>{"m/Wood_Grain"});
    const BakedArt &t = r.model.textures[0];
    CHECK(t.name == "m/Wood_Grain" && !t.has2D && t.texture3D && t.texture3D->width == 16 && t.texture3D->height == 8);
    CHECK(r.model.materials[0].albedoTexture == "m/Wood_Grain");
    CHECK(mentions(r.warnings, "20x12 resampled to 16x8"));
    CHECK(r.model.report.textureBytes > 0);
    CHECK(t.texture3D->format == TexelFormat::Palette4); // one colour: chosen from the colours

    // The import settings' format3d applies to every texture of the model.
    ModelImportSettings compressed;
    CHECK(parseModelImportSettings(R"({ "format3d": "Compressed4x4" })", "m.import.json", compressed, r.errors));
    Result c = convert(g, compressed);
    CHECK(c.ok && c.model.textures[0].texture3D->format == TexelFormat::Compressed4x4);
    CHECK(!parseModelImportSettings(R"({ "format3d": "Jpeg" })", "m.import.json", compressed, c.errors));
    CHECK(mentions(c.errors, "'format3d': A3I5"));

    g.doc["images"][0]["uri"] = "data:image/jpeg;base64," + base64({0xFF, 0xD8, 0xFF, 0xE0, 0, 0, 0, 0});
    Result jpeg = convert(g);
    CHECK(!jpeg.ok && mentions(jpeg.errors, "is a JPEG: export textures as PNG"));
}

TEST(model_textures_have_their_own_format_and_size)
{
    // Two 32x32 textures: the ruin's keeps the model-wide settings, the tuft's has its own.
    std::vector<unsigned char> pixels(32 * 32 * 4, 255), png;
    CHECK(lodepng::encode(png, pixels, 32, 32) == 0);
    Gltf g;
    const std::string uri = "data:image/png;base64," + base64(png);
    g.doc["images"] = json::array({{{"name", "Ruin Stone"}, {"uri", uri}}, {{"name", "tuft"}, {"uri", uri}}});
    g.doc["textures"] = json::array({{{"source", 0}}, {{"source", 1}}});
    g.doc["materials"] = json::array({{{"name", "Stone"}, {"pbrMetallicRoughness", {{"baseColorTexture", {{"index", 0}}}}}},
                                      {{"name", "Grass"}, {"pbrMetallicRoughness", {{"baseColorTexture", {{"index", 1}}}}}}});
    const std::vector<float> uvs = {0, 1, 1, 1, 1, 0, 0, 0};
    g.node({{"name", "Ruin"},
            {"mesh", g.mesh("Ruin", json::array({g.primitive(SQUARE, SQUARE_TRIANGLES, 0, {}, uvs),
                                                 g.primitive(SQUARE, SQUARE_TRIANGLES, 1, {}, uvs)}))}});

    ModelImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseModelImportSettings(R"({ "maxTextureSize": 16, "format3d": "Compressed4x4",
                                        "textures": { "tuft": { "format3d": "Palette16", "maxTextureSize": 8 } } })",
                                   "m.import.json", s, errors));
    Result r = convert(g, s);
    CHECK(r.ok && r.model.textures.size() == 2);
    auto texture = [&](const std::string &name) -> const BakedTexture3D & {
        for (const BakedArt &t : r.model.textures)
            if (t.name == name)
                return *t.texture3D;
        CHECK(false);
        return *r.model.textures[0].texture3D;
    };
    const BakedTexture3D &stone = texture("m/Ruin_Stone"), &tuft = texture("m/tuft");
    CHECK(stone.format == TexelFormat::Compressed4x4 && stone.width == 16);
    CHECK(tuft.format == TexelFormat::Palette16 && tuft.width == 8 && tuft.height == 8);

    // A setting that names no image is an error naming the images there are.
    ModelImportSettings typo;
    CHECK(parseModelImportSettings(R"({ "textures": { "tufts": { "format3d": "Palette16" } } })", "m.import.json",
                                   typo, errors));
    Result t = convert(g, typo);
    CHECK(!t.ok && mentions(t.errors, "'tufts' names no image of the model (its images: Ruin Stone, tuft)"));

    CHECK(!parseModelImportSettings(R"({ "textures": { "tuft": { "format3d": "4x4", "size": 8 } } })",
                                    "m.import.json", typo, errors));
    CHECK(mentions(errors, "'textures': 'tuft': 'format3d': A3I5") &&
          mentions(errors, "'textures': 'tuft': unknown key 'size' (format3d, maxTextureSize)"));
}

TEST(model_errors_say_what_to_do)
{
    Gltf g; // nine materials on one mesh
    json primitives = json::array();
    for (int i = 0; i < 9; i++)
    {
        g.doc["materials"].push_back({{"name", "M" + std::to_string(i)}});
        primitives.push_back(g.primitive(SQUARE, SQUARE_TRIANGLES, i));
    }
    g.node({{"name", "Many"}, {"mesh", g.mesh("Many", primitives)}});
    Result r = convert(g);
    CHECK(!r.ok && mentions(r.errors, "uses 9 materials; a mesh may use 8"));

    Gltf h; // texture coordinates far past the edge
    const std::vector<float> uvs = {0, 0, 10, 0, 10, 1, 0, 1};
    h.node({{"name", "Tiled"}, {"mesh", h.mesh("Tiled", json::array({h.primitive(SQUARE, SQUARE_TRIANGLES, -1, {}, uvs)}))}});
    Result tiled = convert(h);
    CHECK(!tiled.ok && mentions(tiled.errors, "texture coordinates beyond -8 .. 8"));

    std::vector<std::string> errors;
    const std::string garbage = "not gltf";
    ConvertedModel out;
    std::vector<std::string> warnings;
    CHECK(!convertModel(garbage.data(), garbage.size(), "m", "models/m.glb", {}, ModelParts::All, out, errors, warnings));
    CHECK(mentions(errors, "models/m.glb: error: not a glTF 2.0 file"));
}

TEST(model_import_settings_and_excluded_nodes)
{
    ModelImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseModelImportSettings(R"({ "scale": 0.01, "upAxis": "Z", "normals": "flat", // cm
                                        "exclude": ["Camera"], "maxTextureSize": 64, "vertexColors": false,
                                        "quads": false })",
                                   "m.import.json", s, errors));
    CHECK(s.scale == 0.01 && s.zUp && s.normals == ModelImportSettings::Normals::Flat && s.maxTextureSize == 64 &&
          !s.vertexColors && !s.quads && s.exclude == std::vector<std::string>{"Camera"});
    CHECK(!parseModelImportSettings(R"({ "size": 2, "maxTextureSize": 2000 })", "m.import.json", s, errors));
    CHECK(mentions(errors, "unknown key 'size'") && mentions(errors, "'maxTextureSize': a whole number 8..1024"));
    CHECK(modelImportSettingsPath("models/ship.glb") == "models/ship.import.json");

    Gltf g;
    const int keep = g.node({{"name", "Keep"}});
    g.node({{"name", "Camera"}}, keep);
    ModelImportSettings exclude;
    exclude.exclude = {"Camera"};
    Result r = convert(g, exclude);
    json scene = json::parse(r.model.sceneJson, nullptr, true, true);
    CHECK(scene["nodes"].size() == 2 && scene["nodes"][1]["name"] == "Keep");
}

TEST(model_flat_normals_split_vertices)
{
    // A tent: two faces meeting at the ridge (vertices 2 and 3), triangulated so one strip can run
    // through all four triangles. Smooth shares the ridge's vertices; flat gives each face its own.
    const std::vector<float> tent = {0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 2, 0, 0, 2, 0, 1};
    const std::vector<uint16_t> faces = {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5};
    auto vertices = [&](ModelImportSettings::Normals normals) {
        Gltf g;
        g.node({{"name", "Tent"}, {"mesh", g.mesh("Tent", json::array({g.primitive(tent, faces)}))}});
        ModelImportSettings s;
        s.normals = normals;
        Result r = convert(g, s);
        return r.ok ? r.model.meshes[0].surfaces[0].vertices : -1;
    };
    CHECK(vertices(ModelImportSettings::Normals::Smooth) == 6); // one strip through all four triangles
    CHECK(vertices(ModelImportSettings::Normals::Flat) > 6);
}

TEST(models_cpp_defines_meshes_and_textures)
{
    Gltf g;
    g.node({{"name", "Quad"}, {"mesh", g.mesh("Quad", json::array({g.primitive(SQUARE, SQUARE_TRIANGLES)}))}});
    Result r = convert(g);
    const std::string cpp = modelsToCpp({r.model});
    CHECK(cpp.find("const Mesh dlModelMesh0{\"m/Quad\"") != std::string::npos);
    CHECK(cpp.find("MeshEntry dlModelEntry0(dlModelMesh0);") != std::string::npos);
    CHECK(modelReportLine(r.model).find("models/m.gltf: 1 polygons, 4 vertices") == 0); // one quad
    CHECK(linearToSrgb8(0) == 0 && linearToSrgb8(1) == 255 && linearToSrgb8(0.5) == 188);
}

// --- Skins and animations (3D-14) ---

namespace {

// A bar two metres tall on a two-bone armature: Root at the origin holds the bottom corners, Upper
// one metre up holds the top ones; the animation "Bend" turns Upper a quarter turn about z in a
// second. Blender's layout: an Armature node holding the bones and the skinned mesh.
Gltf skinnedBar()
{
    Gltf g;
    const std::vector<float> bar = {-0.5f, 0, 0, 0.5f, 0, 0, 0.5f, 2, 0, -0.5f, 2, 0};
    json p = g.primitive(bar, SQUARE_TRIANGLES);
    p["attributes"]["JOINTS_0"] = g.addJoints({0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0});
    p["attributes"]["WEIGHTS_0"] = g.addFloats({1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0.9f, 0.1f, 0, 0}, 4);
    const int mesh = g.mesh("Bar", json::array({p}));
    const int armature = g.node({{"name", "Armature"}});
    const int root = g.node({{"name", "Root"}}, armature);
    const int upper = g.node({{"name", "Upper"}, {"translation", {0, 1, 0}}}, root);
    const int ibm = g.addFloats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,   // Root: at the origin
                                 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1}, // Upper: one metre up
                                16);
    g.doc["skins"] = json::array({{{"name", "Armature"}, {"joints", {root, upper}}, {"inverseBindMatrices", ibm}}});
    g.node({{"name", "Bar"}, {"mesh", mesh}, {"skin", 0}}, armature);
    const float s = std::sqrt(0.5f);
    const int times = g.addFloats({0, 1}, 1);
    const int turns = g.addFloats({0, 0, 0, 1, 0, 0, s, s}, 4);
    g.doc["animations"] = json::array({{{"name", "Bend"},
                                        {"samplers", {{{"input", times}, {"output", turns}, {"interpolation", "LINEAR"}}}},
                                        {"channels", {{{"sampler", 0}, {"target", {{"node", upper}, {"path", "rotation"}}}}}}}});
    return g;
}

// The converted bar, registered as models.cpp would.
struct RegisteredBar
{
    explicit RegisteredBar(const ConvertedModel &m)
        : model(m), surface{model.meshes[0].surfaces[0].words.data(), int(model.meshes[0].surfaces[0].words.size()),
                            model.meshes[0].surfaces[0].polygons, model.meshes[0].surfaces[0].vertices, 0},
          mesh{"m/Bar", core::hashName("m/Bar"), &surface, 1, surface.polygons, surface.vertices, 0, AABB{}, 2},
          names{"Root", "Upper"}, parents{-1, 0},
          skeleton{"m/Armature", core::hashName("m/Armature"), 2, names, parents, model.skeletons[0].rest.data(), 0},
          animation{"m/Bend", core::hashName("m/Bend"), core::hashName("m/Armature"), 2,
                    model.animations[0].frameCount, model.animations[0].fps, model.animations[0].loop,
                    model.animations[0].poses.data()},
          meshEntry(mesh), skeletonEntry(skeleton), animationEntry(animation)
    {
    }
    ConvertedModel model;
    MeshSurface surface;
    Mesh mesh;
    const char *names[2];
    int8_t parents[2];
    SkeletonData skeleton;
    AnimationData animation;
    MeshEntry meshEntry;
    SkeletonEntry skeletonEntry;
    AnimationEntry animationEntry;
};

// The bar's corners on the screen, drawn through the PC's geometry engine.
struct BarPicture
{
    uint32_t words[4096];
    GeometryCall calls[16];
    GeometryList list{words, 4096, calls, 16};
    GeometryEngine engine;
    ThreeDState registers;

    int leftmost(Node &root) // the smallest x of the kept vertices (-1: nothing kept)
    {
        list.clear();
        renderer_3d::build(root, list, registers);
        list.finish(GxSwap{});
        engine.run(list);
        const PolygonList &kept = engine.polygons();
        if (kept.polygonCount == 0)
            return -1;
        int x = 256;
        for (int i = 0; i < kept.vertexCount; i++)
            x = std::min(x, int(kept.vertices[i].x));
        return x;
    }
};

struct FinishCounter : Node
{
    int count = 0;
    void onFinished(AnimationPlayer &) { count++; }
};

} // namespace

TEST(model_skin_becomes_a_skeleton_with_vertices_in_bone_space)
{
    Gltf g = skinnedBar();
    Result r = convert(g);
    CHECK(r.ok && r.errors.empty());
    CHECK(mentions(r.warnings, "1 vertices follow several bones")); // the 0.9 / 0.1 corner

    CHECK(r.model.skeletons.size() == 1);
    const ConvertedSkeleton &s = r.model.skeletons[0];
    CHECK(s.name == "m/Armature" && s.boneNames == std::vector<std::string>({"Root", "Upper"}));
    CHECK(s.parents == std::vector<int>({-1, 0}) && s.scaleShift == 0);
    CHECK(s.rest[1].position[0] == 0 && s.rest[1].position[1] == 4096 && s.rest[1].rotation[3] == 4096);

    CHECK(r.model.meshes.size() == 1 && r.model.meshes[0].boneCount == 2);
    CHECK(r.model.meshes[0].boundsMax[1] == 2); // bounds in the rest pose, in the model's space

    // A looping animation: 15 samples a second, the last blending back into the first.
    CHECK(r.model.animations.size() == 1);
    const ConvertedAnimation &a = r.model.animations[0];
    CHECK(a.name == "m/Bend" && a.loop && a.fps == 15 && a.frameCount == 15 && a.boneCount == 2);
    const BonePose &halfway = a.poses[7 * 2 + 1]; // Upper at 7/15 s: about 42 degrees
    const double halfTurn = 0.5 * (7.0 / 15) * (3.14159265358979 / 2); // a quaternion holds half the angle
    CHECK(std::abs(halfway.rotation[2] - int(std::lround(std::sin(halfTurn) * 4096))) <= 2);

    // The scene: the skeleton holds the skinned mesh, the player beside it; the armature and the
    // bones are no nodes.
    json scene = json::parse(r.model.sceneJson, nullptr, true, true);
    CHECK(scene["nodes"].size() == 4);
    CHECK(scene["nodes"][1]["type"] == "Skeleton3D" && scene["nodes"][1]["props"]["bones"] == "m/Armature");
    CHECK(scene["nodes"][2]["type"] == "MeshInstance3D" && scene["nodes"][2]["parent"] == "Skeleton3D");
    CHECK(scene["nodes"][3]["type"] == "AnimationPlayer" && scene["nodes"][3]["props"]["library"] == "m");
    CHECK(scene["nodes"][3]["props"]["skeleton"] == "../Skeleton3D");

    const std::string cpp = modelsToCpp({r.model});
    CHECK(cpp.find("const SkeletonData dlSkeleton0{\"m/Armature\"") != std::string::npos);
    CHECK(cpp.find("AnimationEntry dlAnimationEntry0(dlAnimation0);") != std::string::npos);
    CHECK(modelReportLine(r.model).find("; 2 bones, 1 animation") != std::string::npos);

    // Played once: one more sample, ending on the quarter turn.
    ModelImportSettings once;
    once.playOnce = {"Bend"};
    Result r2 = convert(g, once);
    const ConvertedAnimation &b = r2.model.animations[0];
    CHECK(!b.loop && b.frameCount == 16);
    CHECK(std::abs(b.poses[15 * 2 + 1].rotation[2] - 2896) <= 1 && std::abs(b.poses[15 * 2 + 1].rotation[3] - 2896) <= 1);
}

TEST(model_animation_markers_from_import_settings)
{
    Gltf g = skinnedBar(); // "Bend": one second
    ModelImportSettings settings;
    std::vector<std::string> errors;
    CHECK(parseModelImportSettings(R"({ "playOnce": ["Bend"], "markers": { "Bend": { "Tip": 1, "Half": 0.5 } } })",
                                   "m.import.json", settings, errors));
    Result r = convert(g, settings);
    CHECK(r.ok);
    const ConvertedAnimation &a = r.model.animations[0];
    CHECK(a.markers.size() == 2 && a.markers[0].name == "Half" && a.markers[1].name == "Tip"); // in time order
    CHECK(a.markers[0].frameRaw == 7 * 4096 + 2048 && a.markers[1].frameRaw == 15 * 4096);   // in samples
    const std::string cpp = modelsToCpp({r.model});
    CHECK(cpp.find("{\"Half\", fx12::fromRaw(30720)},") != std::string::npos);
    CHECK(cpp.find(", dlAnimationPoses0, dlAnimationMarkers0, 2};") != std::string::npos);

    // A looping animation's end is its start; past the end, or an unknown animation, is an error.
    ModelImportSettings looping;
    looping.markers["Bend"] = {{"Round", 1.0}};
    CHECK(convert(g, looping).model.animations[0].markers[0].frameRaw == 0);
    ModelImportSettings late;
    late.markers["Bend"] = {{"Never", 1.5}};
    CHECK(!convert(g, late).ok);
    ModelImportSettings unknown;
    unknown.markers["Wave"] = {{"Hi", 0}};
    Result u = convert(g, unknown);
    CHECK(!u.ok && u.errors[0].find("no animation 'Wave'") != std::string::npos);
    CHECK(!parseModelImportSettings(R"({ "markers": { "Bend": { "Tip": -1 } } })", "m.import.json", settings, errors));
}

TEST(model_skinned_bar_bends_on_the_geometry_engine)
{
    Gltf g = skinnedBar();
    ModelImportSettings once;
    once.playOnce = {"Bend"};
    Result r = convert(g, once);
    CHECK(r.ok);
    RegisteredBar bar(r.model);

    // The camera at the origin looks down -z; the bar stands 4 m away, its middle at eye height.
    Node root;
    Camera3D camera;
    Skeleton3D skeleton;
    MeshInstance3D body;
    AnimationPlayer player;
    skeleton.setName("Skeleton3D");
    player.setName("AnimationPlayer");
    skeleton.bones = "m/Armature";
    skeleton.position = {0, -1, -4};
    body.mesh = Mesh::find("m/Bar");
    player.library = "m";
    player.autoplay = "Bend";
    player.skeleton.setPath("../Skeleton3D");
    root.addChild(camera);
    root.addChild(skeleton);
    skeleton.addChild(body);
    root.addChild(player);
    player.skeleton.resolve(player);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    static BarPicture picture;

    // At rest the bar is half a metre either side of the centre.
    const int rest = picture.leftmost(root);
    CHECK(rest > 0 && rest < 128);
    // Without its skeleton a skinned mesh isn't drawn.
    skeleton.bones = "nothing";
    CHECK(picture.leftmost(root) == -1);
    skeleton.bones = "m/Armature";

    // A second at 60 frames: the upper half turns a quarter left, its corners a metre left of centre.
    FinishCounter finished;
    player.animationFinished.connect<&FinishCounter::onFinished>(&finished);
    for (int frame = 0; frame < 59; frame++)
        tree.process();
    CHECK(player.isPlaying() && finished.count == 0);
    tree.process();
    CHECK(!player.isPlaying() && finished.count == 1);
    CHECK(std::string(player.currentAnimation()) == "Bend" && player.currentAnimationPosition() == 1);
    const int bent = picture.leftmost(root);
    CHECK(bent > 0 && rest - bent > (128 - rest) * 3 / 4); // twice as far left of centre, within a margin
}

TEST(model_collision_hints_make_static_bodies)
{
    // "Floor-col": drawn, with a StaticBody3D child; "Wall-colonly": a StaticBody3D, its mesh not drawn.
    Gltf g;
    const int floor = g.mesh("Floor", json::array({g.primitive(SQUARE, SQUARE_TRIANGLES)}));
    const int wall = g.mesh("Wall", json::array({g.primitive(SQUARE, SQUARE_TRIANGLES)}));
    g.node({{"name", "Floor-col"}, {"mesh", floor}});
    g.node({{"name", "Wall-colonly"}, {"mesh", wall}, {"translation", {0, 0, 2}}});
    Result r = convert(g);
    CHECK(r.ok && r.errors.empty());
    CHECK(r.model.meshes.size() == 1 && r.model.meshes[0].name == "m/Floor");
    CHECK(r.model.collisionMeshNames == (std::vector<std::string>{"m/Floor", "m/Wall"}));
    CHECK(r.model.collisionMeshes.size() == 2 && r.model.collisionMeshes[1].triangleCount() == 2);
    CHECK(r.model.report.polygons == 1); // one quad: the wall isn't drawn

    json scene = json::parse(r.model.sceneJson, nullptr, true, true);
    CHECK(scene["nodes"].size() == 4);
    CHECK(scene["nodes"][1]["name"] == "Floor" && scene["nodes"][1]["type"] == "MeshInstance3D");
    CHECK(scene["nodes"][2]["name"] == "StaticBody3D" && scene["nodes"][2]["parent"] == "Floor");
    CHECK(scene["nodes"][2]["props"]["shape"] == "Mesh" && scene["nodes"][2]["props"]["collisionMesh"] == "m/Floor");
    CHECK(scene["nodes"][3]["name"] == "Wall" && scene["nodes"][3]["type"] == "StaticBody3D");
    CHECK(scene["nodes"][3]["props"]["collisionMesh"] == "m/Wall" && !scene["nodes"][3]["props"].contains("mesh"));

    // The scene converter takes it once the meshes are registered; models.cpp registers them.
    const ConvertedMesh &m = r.model.meshes[0];
    const ConvertedSurface &s = m.surfaces[0];
    MeshSurface surface{s.words.data(), int(s.words.size()), s.polygons, s.vertices, 0};
    Mesh registered{m.name.c_str(), core::hashName(m.name.c_str()), &surface, 1, s.polygons, s.vertices, 0, AABB{}};
    MeshEntry entry(registered);
    const CollisionMesh floorView = collisionMeshView(r.model.collisionMeshes[0]);
    const CollisionMesh wallView = collisionMeshView(r.model.collisionMeshes[1]);
    CollisionMeshEntry floorEntry(floorView), wallEntry(wallView);
    CHECK(convertScene(r.model.sceneJson).ok());
    const std::string cpp = modelsToCpp({r.model});
    CHECK(cpp.find("CollisionMeshEntry dlCollisionEntry1(dlCollisionMesh1);") != std::string::npos);
}

TEST(model_collision_too_dense_for_a_body_fails_the_build)
{
    // A floor `size` metres square in n x n quads at y = 0.
    auto floorGrid = [](Gltf &g, double size, int n) {
        std::vector<float> positions;
        std::vector<uint16_t> indices;
        for (int z = 0; z <= n; z++)
            for (int x = 0; x <= n; x++)
                positions.insert(positions.end(), {float(size * x / n), 0, float(size * z / n)});
        for (int z = 0; z < n; z++)
            for (int x = 0; x < n; x++)
            {
                const uint16_t a = uint16_t(z * (n + 1) + x), b = uint16_t(a + 1), c = uint16_t(a + n + 1),
                               d = uint16_t(c + 1);
                indices.insert(indices.end(), {a, c, b, b, c, d});
            }
        g.node({{"name", "Floor-colonly"}, {"mesh", g.mesh("Floor", json::array({g.primitive(positions, indices)}))}});
    };
    // 128 triangles in a metre square: a body standing on it gets them all.
    Gltf dense;
    floorGrid(dense, 1, 8);
    Result r = convert(dense);
    CHECK(!r.ok && mentions(r.errors, "collision mesh 'm/Floor': up to 128 triangles near one body"));
    CHECK(mentions(r.errors, "Pieces near a body"));

    // 32 triangles over 8 m: fine, and the report says how many at most.
    Gltf sparse;
    floorGrid(sparse, 8, 4);
    Result s = convert(sparse);
    CHECK(s.ok && s.errors.empty());
    CHECK(s.model.report.collisionTrianglesNearABody > 0 && s.model.report.collisionTrianglesNearABody <= 16);
    CHECK(modelReportLine(s.model).find("near one body (the limit: 48)") != std::string::npos);

    // The body's size comes from the import settings: a 1 m square floor in 4 x 4 (32 triangles) is fine for
    // the default body, but a 6 m wide one moving 2 m a frame gets them all from further away.
    ModelImportSettings giant;
    std::vector<std::string> errors;
    CHECK(parseModelImportSettings(R"({ "collisionBody": { "radius": 3, "height": 4, "move": 2 } })",
                                   "m.import.json", giant, errors));
    CHECK(giant.collisionBody.radius == 3 && giant.collisionBody.height == 4 && giant.collisionBody.move == 2 &&
          giant.collisionBody.floorSnapLength == 0.1);
    CHECK(!parseModelImportSettings(R"({ "collisionBody": { "width": 1 } })", "m.import.json", giant, errors));
    CHECK(mentions(errors, "'collisionBody':"));
    Gltf wide;
    floorGrid(wide, 16, 6); // 72 triangles, about 2.7 m apart
    CHECK(convert(wide).ok);
    CHECK(mentions(convert(wide, giant).errors, "up to 72 triangles near one body"));
}
