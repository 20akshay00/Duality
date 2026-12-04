#include "duality/tools/model_converter.h"

#include "duality/core/hash.h"
#include "duality/platform/packed_command_writer.h"
#include "duality/render/mesh.h"
#include "duality/tools/texture_3d_converter.h"

#include "third_party/cgltf/cgltf.h"
#include "third_party/lodepng/lodepng.h"
#include "third_party/meshoptimizer/src/meshoptimizer.h"
#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::ordered_json;

namespace {

constexpr int MAX_POLYGONS = 2048;  // what the DS draws in a frame
constexpr int MAX_VERTICES = 6144;
constexpr int WRITER_CAPACITY = 65536; // words: 6144 vertices at most 5 words each, and the Begins
constexpr double VERTEX_LIMIT = 8.0 - 1.0 / 4096; // 1.3.12
constexpr double UV_LIMIT = 8.0;                  // stored x 4096 in 16 bits

using Vec3 = std::array<double, 3>;

Vec3 sub(const Vec3 &a, const Vec3 &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3 cross(const Vec3 &a, const Vec3 &b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double length(const Vec3 &v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
Vec3 normalised(const Vec3 &v)
{
    const double l = length(v);
    return l > 0 ? Vec3{v[0] / l, v[1] / l, v[2] / l} : Vec3{0, 1, 0};
}

// A node or resource name as the engine takes it: letters, digits and _ (others become _).
std::string cleanName(const char *name, const std::string &fallback)
{
    std::string out;
    if (name)
        for (const char *c = name; *c; c++)
            out += std::isalnum(static_cast<unsigned char>(*c)) || *c == '_' ? *c : '_';
    return out.empty() ? fallback : out;
}

std::string uniqueName(std::set<std::string> &taken, const std::string &base)
{
    std::string name = base;
    for (int i = 2; taken.count(name); i++)
        name = base + "_" + std::to_string(i);
    taken.insert(name);
    return name;
}

// "red_car" -> "RedCar": the scene's root, named after the file.
std::string pascalCase(const std::string &stem)
{
    std::string out;
    bool upper = true;
    for (char c : stem)
    {
        if (!std::isalnum(static_cast<unsigned char>(c)))
        {
            upper = true;
            continue;
        }
        out += upper ? char(std::toupper(static_cast<unsigned char>(c))) : c;
        upper = false;
    }
    return out.empty() ? std::string("Model") : out;
}

fx12 fxOf(double v) { return fx12::fromRaw(int32_t(std::lround(v * 4096))); }

// To `perUnit` steps a unit (1e5: five decimals); dividing keeps whole numbers whole (1, not 1.0000000000000002).
double roundTo(double v, double perUnit) { return std::round(v * perUnit) / perUnit; }

// --- What the converter gathers before packing ---

struct Corner // one corner of one triangle, as read
{
    Vec3 position{};
    Vec3 normal{};
    double uv[2] = {0, 0};
    double rgba[4] = {1, 1, 1, 1};
    bool hasNormal = false;
};

struct SurfaceBuild
{
    const cgltf_material *material = nullptr;
    std::vector<Corner> corners; // three per triangle
    bool hasUv = false, hasColour = false;
};

// The vertex as the DS gets it (whole numbers, so equal vertices compare equal byte for byte).
struct PackedVertex
{
    int32_t position[3];
    uint32_t normal; // NORMAL's word
    int32_t uv[2];   // TEXCOORD's 1.11.4 values
    uint32_t colour; // rgb15
};

uint16_t rgb15Of(const double rgba[4])
{
    Rgba c;
    c.r = uint8_t(linearToSrgb8(rgba[0]));
    c.g = uint8_t(linearToSrgb8(rgba[1]));
    c.b = uint8_t(linearToSrgb8(rgba[2]));
    c.a = 255;
    return toRgb15(c);
}

Color colourOf(const float rgb[3], double alpha)
{
    Rgba c;
    c.r = uint8_t(linearToSrgb8(rgb[0]));
    c.g = uint8_t(linearToSrgb8(rgb[1]));
    c.b = uint8_t(linearToSrgb8(rgb[2]));
    c.a = 255;
    return Color(toRgb15(c), uint8_t(std::lround(std::clamp(alpha, 0.0, 1.0) * 255)));
}

// The triangles of one primitive, as indices into its vertices.
std::vector<uint32_t> triangleIndices(const cgltf_primitive &p, size_t vertexCount)
{
    std::vector<uint32_t> in;
    const size_t n = p.indices ? p.indices->count : vertexCount;
    in.reserve(n);
    for (size_t i = 0; i < n; i++)
        in.push_back(p.indices ? uint32_t(cgltf_accessor_read_index(p.indices, i)) : uint32_t(i));
    std::vector<uint32_t> out;
    auto add = [&](uint32_t a, uint32_t b, uint32_t c) {
        if (a != b && b != c && a != c)
            out.insert(out.end(), {a, b, c});
    };
    if (p.type == cgltf_primitive_type_triangles)
        for (size_t i = 0; i + 2 < n; i += 3)
            add(in[i], in[i + 1], in[i + 2]);
    else if (p.type == cgltf_primitive_type_triangle_strip)
        for (size_t i = 0; i + 2 < n; i++)
            i % 2 == 0 ? add(in[i], in[i + 1], in[i + 2]) : add(in[i + 1], in[i], in[i + 2]);
    else if (p.type == cgltf_primitive_type_triangle_fan)
        for (size_t i = 1; i + 1 < n; i++)
            add(in[0], in[i], in[i + 1]);
    return out;
}

const cgltf_accessor *attribute(const cgltf_primitive &p, cgltf_attribute_type type, int index = 0)
{
    for (size_t i = 0; i < p.attributes_count; i++)
        if (p.attributes[i].type == type && p.attributes[i].index == index)
            return p.attributes[i].data;
    return nullptr;
}

// --- The converter, one model at a time ---

class Converter
{
public:
    Converter(const std::string &name, const std::string &path, const ModelImportSettings &settings,
              std::vector<std::string> &errors, std::vector<std::string> &warnings)
        : name_(name), path_(path), settings_(settings), errors_(errors), warnings_(warnings)
    {
    }

    bool run(const void *bytes, size_t size, ModelParts parts, ConvertedModel &out);

private:
    void error(const std::string &message) { errors_.push_back(path_ + ": error: " + message); }
    void warning(const std::string &message) { warnings_.push_back(path_ + ": warning: " + message); }
    void warnOnce(const std::string &message)
    {
        if (warned_.insert(message).second)
            warning(message);
    }

    bool included(const cgltf_node &node) const;
    void collect(const cgltf_node &node);
    std::string materialName(const cgltf_material *m);
    std::string textureName(const cgltf_image *image);
    void convertMaterial(const cgltf_material &m, ConvertedModel &out);
    bool convertMesh(const cgltf_mesh &mesh, ConvertedMesh &out);
    void gather(const cgltf_mesh &mesh, std::vector<SurfaceBuild> &surfaces);
    void makeNormals(std::vector<SurfaceBuild> &surfaces) const;
    bool pack(const SurfaceBuild &build, int shift, ConvertedSurface &out);
    bool bakeImage(const cgltf_image &image, const std::string &textureName, BakedArt &out);
    bool imageBytes(const cgltf_image &image, std::vector<uint8_t> &out);
    void addNode(const cgltf_node &node, const std::string &parentPath, bool atRoot, json &nodes,
                 std::set<std::string> &siblings);
    bool isUnlit(const cgltf_material *m) const { return m && m->unlit; }

    std::string name_, path_;
    const ModelImportSettings &settings_;
    std::vector<std::string> &errors_, &warnings_;
    std::set<std::string> warned_;
    const cgltf_data *data_ = nullptr;

    // What the included nodes use, in the order first met.
    std::vector<const cgltf_mesh *> meshes_;
    std::vector<const cgltf_material *> materials_;
    std::vector<const cgltf_image *> images_;
    std::map<const cgltf_mesh *, std::string> meshNames_;
    std::map<const cgltf_material *, std::string> materialNames_;
    std::map<const cgltf_image *, std::string> imageNames_;
    std::set<std::string> takenMeshNames_, takenMaterialNames_, takenImageNames_;
    std::map<const cgltf_mesh *, int> meshPolygons_, meshVertices_;
};

bool Converter::included(const cgltf_node &node) const
{
    return !node.name || std::find(settings_.exclude.begin(), settings_.exclude.end(), node.name) == settings_.exclude.end();
}

// The meshes, materials and images the included nodes use; and what's left out.
void Converter::collect(const cgltf_node &node)
{
    if (!included(node))
        return;
    if (node.camera)
        warnOnce("cameras aren't converted (add a Camera3D in the scene)");
    if (node.light)
        warnOnce("lights aren't converted (add a DirectionalLight3D in the scene)");
    if (node.skin)
        warnOnce("skins aren't converted yet: the mesh is drawn in its rest pose");
    if (const cgltf_mesh *mesh = node.mesh; mesh && !meshNames_.count(mesh))
    {
        meshes_.push_back(mesh);
        const std::string base = cleanName(mesh->name, "mesh_" + std::to_string(meshes_.size()));
        meshNames_[mesh] = name_ + "/" + uniqueName(takenMeshNames_, base);
        for (size_t i = 0; i < mesh->primitives_count; i++)
        {
            const cgltf_primitive &p = mesh->primitives[i];
            if (p.type != cgltf_primitive_type_triangles && p.type != cgltf_primitive_type_triangle_strip &&
                p.type != cgltf_primitive_type_triangle_fan)
            {
                warnOnce("points and lines aren't converted (the DS draws polygons)");
                continue;
            }
            if (p.material && std::find(materials_.begin(), materials_.end(), p.material) == materials_.end())
            {
                materials_.push_back(p.material);
                const cgltf_texture *t = p.material->pbr_metallic_roughness.base_color_texture.texture;
                if (t && t->image && std::find(images_.begin(), images_.end(), t->image) == images_.end())
                    images_.push_back(t->image);
            }
        }
    }
    for (size_t i = 0; i < node.children_count; i++)
        collect(*node.children[i]);
}

std::string Converter::materialName(const cgltf_material *m)
{
    if (!m)
        return "";
    auto found = materialNames_.find(m);
    if (found != materialNames_.end())
        return found->second;
    const std::string base = cleanName(m->name, "material_" + std::to_string(materialNames_.size() + 1));
    return materialNames_[m] = name_ + "/" + uniqueName(takenMaterialNames_, base);
}

std::string Converter::textureName(const cgltf_image *image)
{
    auto found = imageNames_.find(image);
    if (found != imageNames_.end())
        return found->second;
    std::string base;
    if (image->name && *image->name)
        base = cleanName(image->name, "");
    else if (image->uri && std::strncmp(image->uri, "data:", 5) != 0)
        base = cleanName(fs::path(image->uri).stem().string().c_str(), "");
    if (base.empty())
        base = "image_" + std::to_string(imageNames_.size() + 1);
    return imageNames_[image] = name_ + "/" + uniqueName(takenImageNames_, base);
}

void Converter::convertMaterial(const cgltf_material &g, ConvertedModel &out)
{
    ConvertedMaterial c;
    c.name = materialName(&g);
    StandardMaterial3D &m = c.material;
    const cgltf_pbr_metallic_roughness &pbr = g.pbr_metallic_roughness;
    const double alpha = g.alpha_mode == cgltf_alpha_mode_blend ? pbr.base_color_factor[3] : 1.0;
    m.albedoColor = colourOf(pbr.base_color_factor, alpha);
    if (g.alpha_mode == cgltf_alpha_mode_mask)
        warnOnce("material '" + c.name + "': alpha mask: the texture's transparent texels are cut out, "
                 "its cutoff isn't used");
    m.emission = colourOf(g.emissive_factor, 1.0);
    m.emission.alpha = 255;
    m.shadingMode = g.unlit ? ShadingMode::Unshaded : ShadingMode::Lambert;
    m.cullMode = g.double_sided ? CullMode::Disabled : CullMode::Back;
    const cgltf_texture_view &view = pbr.base_color_texture;
    if (view.texture && view.texture->image)
    {
        c.albedoTexture = textureName(view.texture->image);
        if (const cgltf_sampler *s = view.texture->sampler)
            m.textureRepeat = s->wrap_s != cgltf_wrap_mode_clamp_to_edge || s->wrap_t != cgltf_wrap_mode_clamp_to_edge;
        if (view.has_transform)
        {
            m.uv1Scale = {fxOf(view.transform.scale[0]), fxOf(view.transform.scale[1])};
            m.uv1Offset = {fxOf(view.transform.offset[0]), fxOf(view.transform.offset[1])};
            if (view.transform.rotation != 0)
                warnOnce("material '" + c.name + "': a rotated texture transform isn't converted");
        }
    }
    out.materials.push_back(c);
}

// Every triangle of the mesh's primitives, one surface per material.
void Converter::gather(const cgltf_mesh &mesh, std::vector<SurfaceBuild> &surfaces)
{
    const double k = settings_.scale;
    for (size_t pi = 0; pi < mesh.primitives_count; pi++)
    {
        const cgltf_primitive &p = mesh.primitives[pi];
        const cgltf_accessor *positions = attribute(p, cgltf_attribute_type_position);
        if (!positions)
            continue;
        const std::vector<uint32_t> tris = triangleIndices(p, positions->count);
        if (tris.empty())
            continue;
        auto surface = std::find_if(surfaces.begin(), surfaces.end(),
                                    [&](const SurfaceBuild &s) { return s.material == p.material; });
        if (surface == surfaces.end())
        {
            surfaces.push_back(SurfaceBuild{p.material, {}, false, false});
            surface = surfaces.end() - 1;
        }
        const cgltf_accessor *normals = attribute(p, cgltf_attribute_type_normal);
        const cgltf_accessor *uvs = attribute(p, cgltf_attribute_type_texcoord);
        const cgltf_accessor *colours = attribute(p, cgltf_attribute_type_color);
        surface->hasUv = surface->hasUv || uvs;
        surface->hasColour = surface->hasColour || colours;
        for (uint32_t index : tris)
        {
            Corner c;
            float v[4] = {0, 0, 0, 1};
            cgltf_accessor_read_float(positions, index, v, 3);
            c.position = {v[0] * k, v[1] * k, v[2] * k};
            if (normals && settings_.normals == ModelImportSettings::Normals::File)
            {
                cgltf_accessor_read_float(normals, index, v, 3);
                c.normal = normalised({v[0], v[1], v[2]});
                c.hasNormal = true;
            }
            if (uvs)
            {
                cgltf_accessor_read_float(uvs, index, v, 2);
                c.uv[0] = v[0];
                c.uv[1] = v[1];
            }
            if (colours)
            {
                float rgba[4] = {1, 1, 1, 1};
                cgltf_accessor_read_float(colours, index, rgba, cgltf_num_components(colours->type));
                for (int i = 0; i < 4; i++)
                    c.rgba[i] = rgba[i];
            }
            surface->corners.push_back(c);
        }
    }
}

// Flat: each triangle's own normal at its corners. Smooth (asked for, or missing from the file):
// the area-weighted average of the triangles meeting at a position, across the whole mesh.
void Converter::makeNormals(std::vector<SurfaceBuild> &surfaces) const
{
    const bool flat = settings_.normals == ModelImportSettings::Normals::Flat;
    std::map<Vec3, Vec3> sums;
    for (SurfaceBuild &s : surfaces)
        for (size_t t = 0; t + 2 < s.corners.size(); t += 3)
        {
            Corner *c = &s.corners[t];
            const Vec3 face = cross(sub(c[1].position, c[0].position), sub(c[2].position, c[0].position));
            for (int i = 0; i < 3; i++)
            {
                if (c[i].hasNormal)
                    continue;
                if (flat)
                    c[i].normal = normalised(face);
                else
                {
                    Vec3 &sum = sums[c[i].position];
                    for (int a = 0; a < 3; a++)
                        sum[a] += face[a];
                }
            }
        }
    if (flat)
        return;
    for (SurfaceBuild &s : surfaces)
        for (Corner &c : s.corners)
            if (!c.hasNormal)
                c.normal = normalised(sums[c.position]);
}

// One surface's commands: strips, then the triangles no strip took.
bool Converter::pack(const SurfaceBuild &build, int shift, ConvertedSurface &out)
{
    const bool colours = build.hasColour && settings_.vertexColors && isUnlit(build.material);
    if (build.hasColour && settings_.vertexColors && !colours)
        warnOnce("vertex colours are kept only with an unlit material (the DS's lighting replaces them)");
    const double toRaw = 4096.0 / double(1 << shift);
    std::vector<PackedVertex> corners(build.corners.size());
    std::memset(corners.data(), 0, corners.size() * sizeof(PackedVertex));
    for (size_t i = 0; i < build.corners.size(); i++)
    {
        const Corner &c = build.corners[i];
        PackedVertex &v = corners[i];
        for (int a = 0; a < 3; a++)
            v.position[a] = int32_t(std::llround(c.position[a] * toRaw));
        if (colours)
            v.colour = rgb15Of(c.rgba);
        else
            v.normal = gxNormal(int32_t(std::lround(c.normal[0] * 4096)), int32_t(std::lround(c.normal[1] * 4096)),
                                int32_t(std::lround(c.normal[2] * 4096)));
        if (build.hasUv)
            for (int a = 0; a < 2; a++)
            {
                if (std::abs(c.uv[a]) >= UV_LIMIT)
                {
                    error("mesh surface with material '" + out.material + "': texture coordinates beyond -8 .. 8 (a "
                          "texture repeated more than 8 times): scale the UVs down in Blender and set the material's "
                          "uv1Scale");
                    return false;
                }
                v.uv[a] = int32_t(std::lround(c.uv[a] * 4096));
            }
    }
    // Equal vertices shared: the strips need them shared.
    std::vector<uint32_t> remap(corners.size());
    const size_t unique = meshopt_generateVertexRemap(remap.data(), nullptr, corners.size(), corners.data(),
                                                      corners.size(), sizeof(PackedVertex));
    std::vector<PackedVertex> vertices(unique);
    for (size_t i = 0; i < corners.size(); i++)
        vertices[remap[i]] = corners[i];
    const StripRuns runs = makeStrips(remap, unique);

    int stripVertices = 0;
    for (const auto &s : runs.strips)
        stripVertices += int(s.size());
    const int vertexCount = stripVertices + int(runs.triangles.size());
    if (vertexCount > MAX_VERTICES)
    {
        error("a mesh surface needs " + std::to_string(vertexCount) + " vertices, more than the DS draws in a frame (" +
              std::to_string(MAX_VERTICES) + "): simplify it in Blender (Decimate)");
        return false;
    }

    auto writer = std::make_unique<PackedCommandWriter<WRITER_CAPACITY>>();
    PackedCommandWriter<WRITER_CAPACITY> &w = *writer;
    bool first = true;
    PackedVertex last{};
    auto vertex = [&](uint32_t index) {
        const PackedVertex &v = vertices[index];
        if (colours && (first || v.colour != last.colour))
            w.add(GxCommand::Color, {v.colour});
        if (!colours && (first || v.normal != last.normal))
            w.add(GxCommand::Normal, {v.normal});
        if (build.hasUv && (first || v.uv[0] != last.uv[0] || v.uv[1] != last.uv[1]))
            w.texCoord(v.uv[0], v.uv[1]);
        w.add(GxCommand::Vertex16, {gxVertex16XY(v.position[0], v.position[1]), gxVertex16Z(v.position[2])});
        last = v;
        first = false;
    };
    for (const auto &strip : runs.strips)
    {
        w.begin(GxPrimitive::TriangleStrip);
        for (uint32_t i : strip)
            vertex(i);
        w.end();
        out.strips++;
        out.stripTriangles += int(strip.size()) - 2;
    }
    if (!runs.triangles.empty())
    {
        w.begin(GxPrimitive::Triangles);
        for (uint32_t i : runs.triangles)
            vertex(i);
        w.end();
        out.listTriangles = int(runs.triangles.size()) / 3;
    }
    w.close();
    out.words.assign(w.words.begin(), w.words.begin() + w.count);
    out.polygons = w.polygons;
    out.vertices = w.vertices;
    return true;
}

bool Converter::convertMesh(const cgltf_mesh &mesh, ConvertedMesh &out)
{
    out.name = meshNames_[&mesh];
    std::vector<SurfaceBuild> surfaces;
    gather(mesh, surfaces);
    if (surfaces.empty())
    {
        warning("mesh '" + out.name + "' has no triangles: its nodes are plain Node3Ds");
        return false;
    }
    if (int(surfaces.size()) > Mesh::MAX_SURFACES)
    {
        error("mesh '" + out.name + "' uses " + std::to_string(surfaces.size()) + " materials; a mesh may use " +
              std::to_string(Mesh::MAX_SURFACES) + " (join materials in Blender, or split the object)");
        return false;
    }
    makeNormals(surfaces);

    double extent = 0;
    for (int a = 0; a < 3; a++)
    {
        out.boundsMin[a] = INFINITY;
        out.boundsMax[a] = -INFINITY;
    }
    for (const SurfaceBuild &s : surfaces)
        for (const Corner &c : s.corners)
            for (int a = 0; a < 3; a++)
            {
                extent = std::max(extent, std::abs(c.position[a]));
                out.boundsMin[a] = std::min(out.boundsMin[a], c.position[a]);
                out.boundsMax[a] = std::max(out.boundsMax[a], c.position[a]);
            }
    while (extent / double(1 << out.scaleShift) > VERTEX_LIMIT)
        out.scaleShift++;

    for (const SurfaceBuild &s : surfaces)
    {
        ConvertedSurface surface;
        surface.material = materialName(s.material);
        if (!pack(s, out.scaleShift, surface))
            return false;
        out.surfaces.push_back(std::move(surface));
    }
    if (out.polygons() > MAX_POLYGONS || out.vertices() > MAX_VERTICES)
    {
        error("mesh '" + out.name + "' has " + std::to_string(out.polygons()) + " polygons and " +
              std::to_string(out.vertices()) + " vertices; the DS draws " + std::to_string(MAX_POLYGONS) + " and " +
              std::to_string(MAX_VERTICES) + " a frame: simplify it in Blender (Decimate)");
        return false;
    }
    return true;
}

// The image's file bytes: inside the .glb, a data: URI, or a file beside the model.
bool Converter::imageBytes(const cgltf_image &image, std::vector<uint8_t> &out)
{
    if (image.buffer_view)
    {
        const uint8_t *bytes = cgltf_buffer_view_data(image.buffer_view);
        if (!bytes)
            return false;
        out.assign(bytes, bytes + image.buffer_view->size);
        return true;
    }
    if (!image.uri)
        return false;
    const std::string uri = image.uri;
    if (uri.rfind("data:", 0) == 0)
    {
        const size_t comma = uri.find(";base64,");
        if (comma == std::string::npos)
            return false;
        const std::string base64 = uri.substr(comma + 8);
        size_t size = base64.size() / 4 * 3;
        if (!base64.empty() && base64.back() == '=')
            size -= base64.size() > 1 && base64[base64.size() - 2] == '=' ? 2 : 1;
        cgltf_options options{};
        void *decoded = nullptr;
        if (cgltf_load_buffer_base64(&options, size, base64.c_str(), &decoded) != cgltf_result_success)
            return false;
        out.assign(static_cast<uint8_t *>(decoded), static_cast<uint8_t *>(decoded) + size);
        std::free(decoded);
        return true;
    }
    std::string file = uri;
    file.resize(cgltf_decode_uri(file.data()));
    std::ifstream in(fs::path(path_).parent_path() / fs::path(file), std::ios::binary);
    if (!in)
        return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

// The largest power of two not above `side` (and `limit`), at least 8.
int textureSide(int side, int limit)
{
    int p = 8;
    while (p * 2 <= std::min(side, limit))
        p *= 2;
    return p;
}

bool Converter::bakeImage(const cgltf_image &image, const std::string &textureName, BakedArt &out)
{
    std::vector<uint8_t> bytes;
    if (!imageBytes(image, bytes))
    {
        error("texture '" + textureName + "': can't read its image" +
              (image.uri ? " '" + std::string(image.uri).substr(0, 60) + "'" : std::string()));
        return false;
    }
    if (bytes.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xD8)
    {
        error("texture '" + textureName + "' is a JPEG: export textures as PNG (Blender's glTF export: Images: PNG)");
        return false;
    }
    std::vector<unsigned char> rgba;
    unsigned w = 0, h = 0;
    if (bytes.size() < 8 || bytes[0] != 0x89 || lodepng::decode(rgba, w, h, bytes.data(), bytes.size()) != 0)
    {
        error("texture '" + textureName + "': its image isn't a PNG the converter can read");
        return false;
    }
    // Resampled to powers of two: each texel the average of the image's pixels it covers
    // (colours weighted by alpha, so transparent pixels don't darken the edges).
    const int tw = textureSide(int(w), settings_.maxTextureSize), th = textureSide(int(h), settings_.maxTextureSize);
    ArtImage art;
    art.width = tw;
    art.height = th;
    art.frames.assign(1, std::vector<Rgba>(size_t(tw) * th));
    art.durationsMs = {100};
    for (int y = 0; y < th; y++)
        for (int x = 0; x < tw; x++)
        {
            const int x0 = x * int(w) / tw, x1 = std::max(x0 + 1, (x + 1) * int(w) / tw);
            const int y0 = y * int(h) / th, y1 = std::max(y0 + 1, (y + 1) * int(h) / th);
            double sum[4] = {0, 0, 0, 0};
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++)
                {
                    const unsigned char *p = &rgba[(size_t(sy) * w + sx) * 4];
                    for (int c = 0; c < 3; c++)
                        sum[c] += p[c] * double(p[3]);
                    sum[3] += p[3];
                }
            const double count = double(x1 - x0) * (y1 - y0);
            Rgba &t = art.frames[0][size_t(y) * tw + x];
            if (sum[3] > 0)
            {
                t.r = uint8_t(std::lround(sum[0] / sum[3]));
                t.g = uint8_t(std::lround(sum[1] / sum[3]));
                t.b = uint8_t(std::lround(sum[2] / sum[3]));
            }
            t.a = uint8_t(std::lround(sum[3] / count));
        }
    if (tw != int(w) || th != int(h))
        warning("texture '" + textureName + "': " + std::to_string(w) + "x" + std::to_string(h) + " resampled to " +
                std::to_string(tw) + "x" + std::to_string(th) + " (maxTextureSize " +
                std::to_string(settings_.maxTextureSize) + ", powers of two)");
    if (!bakeArtTiming(art, textureName, path_, out, errors_))
        return false;
    BakedTexture3D t3;
    if (!bakeTexture3D(art, std::nullopt, path_ + " (" + textureName + ")", t3, errors_, warnings_))
        return false;
    out.has2D = false;
    out.texture3D = std::move(t3);
    return true;
}

// A rotation (rows) and scale from a node's local matrix (column-major, glTF's).
struct NodeTransform
{
    Vec3 position{}, rotation{}, scale{1, 1, 1};
};

NodeTransform decompose(const double m[16], bool &mirrored)
{
    NodeTransform t;
    t.position = {m[12], m[13], m[14]};
    double rows[3][3];
    for (int c = 0; c < 3; c++)
    {
        const Vec3 column = {m[c * 4], m[c * 4 + 1], m[c * 4 + 2]};
        t.scale[c] = length(column);
        for (int r = 0; r < 3; r++)
            rows[r][c] = t.scale[c] > 0 ? column[r] / t.scale[c] : (r == c ? 1 : 0);
    }
    const double det = rows[0][0] * (rows[1][1] * rows[2][2] - rows[1][2] * rows[2][1]) -
                       rows[0][1] * (rows[1][0] * rows[2][2] - rows[1][2] * rows[2][0]) +
                       rows[0][2] * (rows[1][0] * rows[2][1] - rows[1][1] * rows[2][0]);
    mirrored = det < 0;
    if (mirrored) // a mirror: x scale negative, so the rest is a rotation
    {
        t.scale[0] = -t.scale[0];
        for (int r = 0; r < 3; r++)
            rows[r][0] = -rows[r][0];
    }
    t.rotation = eulerYxzDegrees(rows);
    return t;
}

json numbers(const Vec3 &v, double perUnit)
{
    return json::array({roundTo(v[0], perUnit) + 0.0, roundTo(v[1], perUnit) + 0.0, roundTo(v[2], perUnit) + 0.0});
}

void Converter::addNode(const cgltf_node &node, const std::string &parentPath, bool atRoot, json &nodes,
                        std::set<std::string> &siblings)
{
    if (!included(node))
        return;
    float local[16];
    cgltf_node_transform_local(&node, local);
    double m[16];
    for (int i = 0; i < 16; i++)
        m[i] = local[i];
    if (atRoot && settings_.zUp) // Z up -> Y up: a quarter turn about x, before the node's own
    {
        double turned[16];
        for (int c = 0; c < 4; c++)
        {
            turned[c * 4 + 0] = m[c * 4 + 0];
            turned[c * 4 + 1] = m[c * 4 + 2];
            turned[c * 4 + 2] = -m[c * 4 + 1];
            turned[c * 4 + 3] = m[c * 4 + 3];
        }
        std::memcpy(m, turned, sizeof m);
    }
    for (int i = 12; i < 15; i++)
        m[i] *= settings_.scale; // the import scale is in the positions (and the vertices), not a node's scale
    bool mirrored = false;
    const NodeTransform t = decompose(m, mirrored);
    if (mirrored)
        warnOnce("node '" + std::string(node.name ? node.name : "") + "' is mirrored (a negative scale): its faces "
                 "turn inside out on the DS unless its material draws both sides");

    const std::string name = uniqueName(siblings, cleanName(node.name, "Node"));
    const bool hasMesh = node.mesh && meshPolygons_.count(node.mesh) && meshPolygons_[node.mesh] >= 0;
    json entry = json::object();
    entry["name"] = name;
    entry["type"] = hasMesh ? "MeshInstance3D" : "Node3D";
    entry["parent"] = parentPath;
    json props = json::object();
    if (hasMesh)
        props["mesh"] = meshNames_[node.mesh];
    if (roundTo(t.position[0], 1e5) != 0 || roundTo(t.position[1], 1e5) != 0 || roundTo(t.position[2], 1e5) != 0)
        props["position"] = numbers(t.position, 1e5);
    if (roundTo(t.rotation[0], 1e3) != 0 || roundTo(t.rotation[1], 1e3) != 0 || roundTo(t.rotation[2], 1e3) != 0)
        props["rotation"] = numbers(t.rotation, 1e3);
    if (roundTo(t.scale[0], 1e5) != 1 || roundTo(t.scale[1], 1e5) != 1 || roundTo(t.scale[2], 1e5) != 1)
        props["scale"] = numbers(t.scale, 1e5);
    if (!props.empty())
        entry["props"] = props;
    nodes.push_back(entry);

    const std::string path = parentPath == "." ? name : parentPath + "/" + name;
    std::set<std::string> children;
    for (size_t i = 0; i < node.children_count; i++)
        addNode(*node.children[i], path, false, nodes, children);
}

bool Converter::run(const void *bytes, size_t size, ModelParts parts, ConvertedModel &out)
{
    out.name = name_;
    out.source = path_;
    cgltf_options options{};
    cgltf_data *data = nullptr;
    cgltf_result r = cgltf_parse(&options, bytes, size, &data);
    if (r != cgltf_result_success)
    {
        error("not a glTF 2.0 file cgltf can read (" + std::to_string(int(r)) + "): export .glb or .gltf from Blender");
        return false;
    }
    std::unique_ptr<cgltf_data, void (*)(cgltf_data *)> owned(data, cgltf_free);
    data_ = data;
    if (parts != ModelParts::Names)
    {
        r = cgltf_load_buffers(&options, data, path_.c_str());
        if (r != cgltf_result_success)
        {
            error("can't load its buffers (a .gltf's .bin file missing?)");
            return false;
        }
        if (cgltf_validate(data) != cgltf_result_success)
        {
            error("the file doesn't pass glTF validation (cgltf_validate): export it again");
            return false;
        }
    }
    if (data->animations_count)
        warnOnce("animations aren't converted yet");

    const cgltf_scene *scene = data->scene ? data->scene : data->scenes_count ? &data->scenes[0] : nullptr;
    std::vector<const cgltf_node *> roots;
    if (scene)
        for (size_t i = 0; i < scene->nodes_count; i++)
            roots.push_back(scene->nodes[i]);
    else
        for (size_t i = 0; i < data->nodes_count; i++)
            if (!data->nodes[i].parent)
                roots.push_back(&data->nodes[i]);
    for (const cgltf_node *n : roots)
        collect(*n);

    // Materials and textures named in first-use order, so names don't depend on the parts made.
    for (const cgltf_material *m : materials_)
        convertMaterial(*m, out);
    for (const cgltf_image *image : images_)
        out.textureNames.push_back(textureName(image));
    for (const cgltf_mesh *mesh : meshes_)
        out.meshNames.push_back(meshNames_[mesh]);

    const size_t errorsBefore = errors_.size();
    if (parts != ModelParts::Names)
    {
        for (const cgltf_mesh *mesh : meshes_)
        {
            ConvertedMesh converted;
            if (convertMesh(*mesh, converted))
            {
                meshPolygons_[mesh] = converted.polygons();
                meshVertices_[mesh] = converted.vertices();
                out.report.commandBytes += converted.words() * 4;
                out.meshes.push_back(std::move(converted));
            }
            else
                meshPolygons_[mesh] = -1; // drawn as a Node3D
        }
        if (parts == ModelParts::All)
            for (const cgltf_image *image : images_)
            {
                BakedArt art;
                if (bakeImage(*image, textureName(image), art))
                {
                    out.report.textureBytes += art.texture3D->vramBytes();
                    out.report.paletteBytes += art.texture3D->paletteBytes();
                    out.textures.push_back(std::move(art));
                }
            }
    }
    else
        for (const cgltf_mesh *mesh : meshes_) // names only: every mesh with triangles counts as one
        {
            bool triangles = false;
            for (size_t i = 0; i < mesh->primitives_count; i++)
                triangles = triangles || mesh->primitives[i].type == cgltf_primitive_type_triangles ||
                            mesh->primitives[i].type == cgltf_primitive_type_triangle_strip ||
                            mesh->primitives[i].type == cgltf_primitive_type_triangle_fan;
            meshPolygons_[mesh] = triangles ? 0 : -1;
        }

    // The scene: a Node3D named after the file, the glTF's nodes below it.
    json nodes = json::array();
    nodes.push_back(json{{"name", pascalCase(fs::path(name_).filename().string())}, {"type", "Node3D"}});
    std::set<std::string> siblings;
    for (const cgltf_node *n : roots)
        addNode(*n, ".", true, nodes, siblings);
    std::function<void(const cgltf_node &)> count = [&](const cgltf_node &n) {
        if (!included(n))
            return;
        if (n.mesh && meshPolygons_.count(n.mesh) && meshPolygons_[n.mesh] > 0)
        {
            out.report.polygons += meshPolygons_[n.mesh];
            out.report.vertices += meshVertices_[n.mesh];
        }
        for (size_t i = 0; i < n.children_count; i++)
            count(*n.children[i]);
    };
    for (const cgltf_node *n : roots)
        count(*n);
    out.sceneJson = "{\n  // Made by the model converter from " + path_ + ". Do not edit: edit the model.\n  \"nodes\": " +
                    nodes.dump(2) + "\n}\n";
    if (out.report.polygons > MAX_POLYGONS || out.report.vertices > MAX_VERTICES)
        warning("the whole model draws " + std::to_string(out.report.polygons) + " polygons and " +
                std::to_string(out.report.vertices) + " vertices, more than the DS draws in a frame (" +
                std::to_string(MAX_POLYGONS) + " / " + std::to_string(MAX_VERTICES) + ")");
    return errors_.size() == errorsBefore;
}

std::string hex32(uint32_t v)
{
    char text[16];
    std::snprintf(text, sizeof text, "0x%08lxu", static_cast<unsigned long>(v));
    return text;
}

} // namespace

int ConvertedMesh::polygons() const
{
    int n = 0;
    for (const ConvertedSurface &s : surfaces)
        n += s.polygons;
    return n;
}

int ConvertedMesh::vertices() const
{
    int n = 0;
    for (const ConvertedSurface &s : surfaces)
        n += s.vertices;
    return n;
}

int ConvertedMesh::words() const
{
    int n = 0;
    for (const ConvertedSurface &s : surfaces)
        n += int(s.words.size());
    return n;
}

int linearToSrgb8(double linear)
{
    linear = std::clamp(linear, 0.0, 1.0);
    const double srgb = linear <= 0.0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
    return int(std::lround(srgb * 255));
}

// R = Ry(y) Rx(x) Rz(z) (euler_angles.h). Multiplied out, its third column's middle row is -sin x,
// the first and last rows of that column are sin y cos x and cos y cos x, and the middle row's
// first two entries are cos x sin z and cos x cos z. At cos x = 0 (x = +-90 degrees) only y + z
// or y - z is fixed: z is taken as 0 and y read from the first column (cos y, 0, -sin y).
std::array<double, 3> eulerYxzDegrees(const double r[3][3])
{
    constexpr double DEGREES = 180.0 / 3.14159265358979323846;
    const double sinX = std::clamp(-r[1][2], -1.0, 1.0);
    double x = std::asin(sinX), y, z;
    if (std::abs(sinX) < 1 - 1e-9)
    {
        y = std::atan2(r[0][2], r[2][2]);
        z = std::atan2(r[1][0], r[1][1]);
    }
    else
    {
        y = std::atan2(-r[2][0], r[0][0]);
        z = 0;
    }
    return {x * DEGREES, y * DEGREES, z * DEGREES};
}

// meshoptimizer orders the triangles for strips and joins them (with restarts); its strips are
// then read back as triangles and joined again here, by the DS's rule, so a strip never needs a
// repeated vertex to fix its winding (the DS would draw that as a degenerate polygon and count it).
StripRuns makeStrips(const std::vector<uint32_t> &triangles, size_t vertexCount)
{
    StripRuns runs;
    if (triangles.empty())
        return runs;
    std::vector<uint32_t> ordered(triangles.size());
    meshopt_optimizeVertexCacheStrip(ordered.data(), triangles.data(), triangles.size(), vertexCount);
    std::vector<uint32_t> stripped(meshopt_stripifyBound(triangles.size()));
    const uint32_t RESTART = ~0u;
    stripped.resize(meshopt_stripify(stripped.data(), ordered.data(), ordered.size(), vertexCount, RESTART));

    std::vector<std::array<uint32_t, 3>> sequence; // the strips' triangles, in order
    size_t start = 0;
    for (size_t i = 0; i <= stripped.size(); i++)
    {
        if (i < stripped.size() && stripped[i] != RESTART)
            continue;
        for (size_t k = start; k + 2 < i; k++)
        {
            const bool even = (k - start) % 2 == 0;
            std::array<uint32_t, 3> t = even ? std::array<uint32_t, 3>{stripped[k], stripped[k + 1], stripped[k + 2]}
                                             : std::array<uint32_t, 3>{stripped[k + 1], stripped[k], stripped[k + 2]};
            if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2])
                sequence.push_back(t);
        }
        start = i + 1;
    }

    std::vector<uint32_t> strip;
    auto close = [&]() {
        if (strip.size() == 3)
            runs.triangles.insert(runs.triangles.end(), strip.begin(), strip.end());
        else if (strip.size() > 3)
            runs.strips.push_back(strip);
        strip.clear();
    };
    // The vertex `t` adds after edge (a, b), if `t` is (a, b, v) turned round.
    auto follows = [](const std::array<uint32_t, 3> &t, uint32_t a, uint32_t b, uint32_t &v) {
        for (int r = 0; r < 3; r++)
            if (t[r] == a && t[(r + 1) % 3] == b)
            {
                v = t[(r + 2) % 3];
                return true;
            }
        return false;
    };
    for (const auto &t : sequence)
    {
        uint32_t v = 0;
        if (!strip.empty())
        {
            const size_t k = strip.size() - 2; // the next triangle's index in the strip
            const uint32_t a = k % 2 == 0 ? strip[k] : strip[k + 1], b = k % 2 == 0 ? strip[k + 1] : strip[k];
            if (follows(t, a, b, v))
            {
                strip.push_back(v);
                continue;
            }
            if (strip.size() == 3) // a single triangle may start from another corner
            {
                bool joined = false;
                for (int r = 1; r < 3 && !joined; r++)
                {
                    const std::array<uint32_t, 3> turned = {strip[r], strip[(r + 1) % 3], strip[(r + 2) % 3]};
                    if (follows(t, turned[2], turned[1], v))
                    {
                        strip.assign(turned.begin(), turned.end());
                        strip.push_back(v);
                        joined = true;
                    }
                }
                if (joined)
                    continue;
            }
            close();
        }
        strip.assign(t.begin(), t.end());
    }
    close();
    return runs;
}

std::string modelImportSettingsPath(const std::string &modelPath)
{
    fs::path p = fs::path(modelPath);
    p.replace_extension(".import.json");
    return p.generic_string();
}

bool parseModelImportSettings(const std::string &text, const std::string &path, ModelImportSettings &out,
                              std::vector<std::string> &errors)
{
    json j;
    try
    {
        j = json::parse(text, nullptr, true, /*ignore_comments=*/true);
    }
    catch (const json::parse_error &e)
    {
        errors.push_back(path + ": error: not valid JSON: " + e.what());
        return false;
    }
    if (!j.is_object())
    {
        errors.push_back(path + ": error: the import settings are an object { ... }");
        return false;
    }
    const size_t before = errors.size();
    auto error = [&](const std::string &m) { errors.push_back(path + ": error: " + m); };
    for (const auto &[key, v] : j.items())
    {
        if (key == "scale")
        {
            if (!v.is_number() || v.get<double>() <= 0)
                error("'scale': a number above 0");
            else
                out.scale = v.get<double>();
        }
        else if (key == "upAxis")
        {
            if (v != "Y" && v != "Z")
                error("'upAxis': \"Y\" or \"Z\"");
            else
                out.zUp = v == "Z";
        }
        else if (key == "normals")
        {
            if (v == "file")
                out.normals = ModelImportSettings::Normals::File;
            else if (v == "smooth")
                out.normals = ModelImportSettings::Normals::Smooth;
            else if (v == "flat")
                out.normals = ModelImportSettings::Normals::Flat;
            else
                error("'normals': \"file\", \"smooth\" or \"flat\"");
        }
        else if (key == "exclude")
        {
            out.exclude.clear();
            if (!v.is_array())
                error("'exclude': a list of node names");
            else
                for (const auto &n : v)
                    if (n.is_string())
                        out.exclude.push_back(n.get<std::string>());
                    else
                        error("'exclude': a list of node names");
        }
        else if (key == "maxTextureSize")
        {
            if (!v.is_number_integer() || v.get<int>() < 8 || v.get<int>() > 1024)
                error("'maxTextureSize': a whole number 8..1024");
            else
                out.maxTextureSize = v.get<int>();
        }
        else if (key == "vertexColors")
        {
            if (!v.is_boolean())
                error("'vertexColors': true or false");
            else
                out.vertexColors = v.get<bool>();
        }
        else
            error("unknown key '" + key + "' (scale, upAxis, normals, exclude, maxTextureSize, vertexColors)");
    }
    return errors.size() == before;
}

std::vector<std::string> findModelFiles(const std::string &root)
{
    std::vector<std::string> files;
    std::error_code ec;
    if (!fs::is_directory(root, ec))
        return files;
    for (const auto &entry : fs::recursive_directory_iterator(root, ec))
    {
        const std::string ext = entry.path().extension().string();
        if (entry.is_regular_file() && (ext == ".glb" || ext == ".gltf"))
            files.push_back(entry.path().generic_string());
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::string modelName(const std::string &root, const std::string &path)
{
    fs::path relative = fs::path(path).lexically_relative(root);
    relative.replace_extension();
    return relative.generic_string();
}

bool convertModel(const void *data, size_t size, const std::string &name, const std::string &path,
                  const ModelImportSettings &settings, ModelParts parts, ConvertedModel &out,
                  std::vector<std::string> &errors, std::vector<std::string> &warnings)
{
    Converter converter(name, path, settings, errors, warnings);
    return converter.run(data, size, parts, out);
}

bool convertModelFile(const std::string &root, const std::string &path, ModelParts parts, ConvertedModel &out,
                      std::vector<std::string> &errors, std::vector<std::string> &warnings)
{
    ModelImportSettings settings;
    const std::string settingsPath = modelImportSettingsPath(path);
    std::error_code ec;
    if (fs::exists(settingsPath, ec))
    {
        std::ifstream in(settingsPath, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        if (!parseModelImportSettings(text.str(), settingsPath, settings, errors))
            return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        errors.push_back(path + ": error: can't read the file");
        return false;
    }
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return convertModel(bytes.data(), bytes.size(), modelName(root, path), path, settings, parts, out, errors,
                        warnings);
}

std::vector<ConvertedModel> convertModelFolder(const std::string &root, ModelParts parts,
                                               std::vector<std::string> &errors, std::vector<std::string> &warnings)
{
    std::vector<ConvertedModel> models;
    for (const std::string &file : findModelFiles(root))
        if (ConvertedModel m; convertModelFile(root, file, parts, m, errors, warnings))
            models.push_back(std::move(m));
    return models;
}

std::string modelsToCpp(const std::vector<ConvertedModel> &models)
{
    std::vector<BakedArt> textures;
    for (const ConvertedModel &m : models)
        textures.insert(textures.end(), m.textures.begin(), m.textures.end());
    std::ostringstream o;
    o << "// Generated by dlscene from the models folder (docs/3d.html, section 5j). Do not edit; edit the "
         "models.\n\n";
    if (!textures.empty())
        o << artToCpp(textures) << "\n";
    o << "#include \"duality/render/mesh.h\"\n\n#include <cstdint>\n\nnamespace {\n";
    int index = 0;
    for (const ConvertedModel &model : models)
        for (const ConvertedMesh &mesh : model.meshes)
        {
            const std::string id = std::to_string(index++);
            o << "\n// \"" << mesh.name << "\": " << mesh.surfaces.size() << (mesh.surfaces.size() == 1 ? " surface, " : " surfaces, ")
              << mesh.polygons() << " polygons, " << mesh.vertices() << " vertices, scaleShift " << mesh.scaleShift << "\n";
            for (size_t s = 0; s < mesh.surfaces.size(); s++)
            {
                const ConvertedSurface &surface = mesh.surfaces[s];
                o << "alignas(4) const uint32_t dlModelWords" << id << "_" << s << "[] = {";
                for (size_t i = 0; i < surface.words.size(); i++)
                    o << (i % 8 == 0 ? "\n    " : " ") << hex32(surface.words[i]) << ",";
                o << "\n};\n";
            }
            o << "const MeshSurface dlModelSurfaces" << id << "[] = {\n";
            for (size_t s = 0; s < mesh.surfaces.size(); s++)
            {
                const ConvertedSurface &surface = mesh.surfaces[s];
                const uint32_t material = surface.material.empty() ? 0 : core::hashName(surface.material.c_str());
                o << "    {dlModelWords" << id << "_" << s << ", " << surface.words.size() << ", " << surface.polygons
                  << ", " << surface.vertices << ", " << hex32(material) << "}, // "
                  << (surface.material.empty() ? "(no material)" : surface.material) << "\n";
            }
            o << "};\n";
            auto raw = [](double v) { return "fx12::fromRaw(" + std::to_string(std::lround(v * 4096)) + ")"; };
            o << "const Mesh dlModelMesh" << id << "{\"" << mesh.name << "\", " << hex32(core::hashName(mesh.name.c_str()))
              << ", dlModelSurfaces" << id << ", " << mesh.surfaces.size() << ", " << mesh.polygons() << ", "
              << mesh.vertices() << ", " << mesh.scaleShift << ",\n    AABB{{" << raw(mesh.boundsMin[0]) << ", "
              << raw(mesh.boundsMin[1]) << ", " << raw(mesh.boundsMin[2]) << "}, {"
              << raw(mesh.boundsMax[0] - mesh.boundsMin[0]) << ", " << raw(mesh.boundsMax[1] - mesh.boundsMin[1])
              << ", " << raw(mesh.boundsMax[2] - mesh.boundsMin[2]) << "}}};\n";
            o << "MeshEntry dlModelEntry" << id << "(dlModelMesh" << id << ");\n";
        }
    o << "\n} // namespace\n";
    return o.str();
}

std::string modelReportLine(const ConvertedModel &model)
{
    const ModelReport &r = model.report;
    char text[256];
    std::snprintf(text, sizeof text,
                  "%s: %d polygons, %d vertices a draw (the DS: 2048, 6144 a frame); %.1f KB of commands; "
                  "textures %.1f KB + %d B palettes",
                  model.source.c_str(), r.polygons, r.vertices, r.commandBytes / 1024.0, r.textureBytes / 1024.0,
                  r.paletteBytes);
    return text;
}

std::vector<ConvertedMaterial> mergeMaterials(const std::vector<ConvertedMaterial> &files,
                                              const std::vector<ConvertedModel> &models)
{
    std::vector<ConvertedMaterial> merged = files;
    std::set<std::string> names;
    for (const ConvertedMaterial &m : files)
        names.insert(m.name);
    for (const ConvertedModel &model : models)
        for (const ConvertedMaterial &m : model.materials)
            if (names.insert(m.name).second)
                merged.push_back(m);
    return merged;
}
