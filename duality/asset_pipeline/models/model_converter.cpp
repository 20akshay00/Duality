#include "duality/asset_pipeline/models/model_converter.h"

#include "duality/asset_pipeline/art/texture_3d_converter.h"
#include "duality/core/hash.h"
#include "duality/nodes/servers/physics_server3d.h"
#include "duality/platform/three_d/packed_command_writer.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/skeleton_data.h"
#include "duality/render/textures/texture.h"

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

// --- Matrices for skins: 4x4, column-major like glTF's ---

using Mat4 = std::array<double, 16>;

Mat4 identity4() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }

Mat4 mat4Of(const float m[16])
{
    Mat4 out;
    for (int i = 0; i < 16; i++)
        out[i] = m[i];
    return out;
}

Mat4 multiply(const Mat4 &a, const Mat4 &b)
{
    Mat4 out{};
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
            for (int k = 0; k < 4; k++)
                out[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
    return out;
}

Vec3 transformPoint(const Mat4 &m, const Vec3 &v)
{
    return {m[0] * v[0] + m[4] * v[1] + m[8] * v[2] + m[12], m[1] * v[0] + m[5] * v[1] + m[9] * v[2] + m[13],
            m[2] * v[0] + m[6] * v[1] + m[10] * v[2] + m[14]};
}

Vec3 transformDirection(const Mat4 &m, const Vec3 &v)
{
    return {m[0] * v[0] + m[4] * v[1] + m[8] * v[2], m[1] * v[0] + m[5] * v[1] + m[9] * v[2],
            m[2] * v[0] + m[6] * v[1] + m[10] * v[2]};
}

// The model's frame from glTF's: Z up turned to Y up if asked, then the import scale.
Mat4 modelFrame(const ModelImportSettings &s)
{
    Mat4 m = identity4();
    if (s.zUp) // (x, y, z) -> (x, z, -y)
        m = {1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1};
    for (int i = 0; i < 12; i++)
        m[i] *= s.scale;
    return m;
}

// A bone in the model's space, before it's stored (BonePose): where, how turned (x, y, z, w), and
// the scale its matrix had (folded into the vertices).
struct BonePlace
{
    Vec3 position{};
    double rotation[4] = {0, 0, 0, 1};
    double scale = 1;
};

// A matrix's rotation, scale and translation (the scale taken as uniform: the columns' mean length).
BonePlace bonePlaceOf(const Mat4 &m)
{
    BonePlace b;
    b.position = {m[12], m[13], m[14]};
    double r[3][3];
    double lengths[3];
    for (int c = 0; c < 3; c++)
        lengths[c] = length({m[c * 4], m[c * 4 + 1], m[c * 4 + 2]});
    b.scale = (lengths[0] + lengths[1] + lengths[2]) / 3;
    for (int c = 0; c < 3; c++)
        for (int row = 0; row < 3; row++)
            r[row][c] = lengths[c] > 0 ? m[c * 4 + row] / lengths[c] : (row == c ? 1 : 0);
    // The quaternion of a rotation matrix, from its largest diagonal term (Shepperd's method).
    double *q = b.rotation;
    const double trace = r[0][0] + r[1][1] + r[2][2];
    if (trace > 0)
    {
        const double s = std::sqrt(trace + 1) * 2;
        q[3] = s / 4;
        q[0] = (r[2][1] - r[1][2]) / s;
        q[1] = (r[0][2] - r[2][0]) / s;
        q[2] = (r[1][0] - r[0][1]) / s;
    }
    else if (r[0][0] > r[1][1] && r[0][0] > r[2][2])
    {
        const double s = std::sqrt(1 + r[0][0] - r[1][1] - r[2][2]) * 2;
        q[3] = (r[2][1] - r[1][2]) / s;
        q[0] = s / 4;
        q[1] = (r[0][1] + r[1][0]) / s;
        q[2] = (r[0][2] + r[2][0]) / s;
    }
    else if (r[1][1] > r[2][2])
    {
        const double s = std::sqrt(1 + r[1][1] - r[0][0] - r[2][2]) * 2;
        q[3] = (r[0][2] - r[2][0]) / s;
        q[0] = (r[0][1] + r[1][0]) / s;
        q[1] = s / 4;
        q[2] = (r[1][2] + r[2][1]) / s;
    }
    else
    {
        const double s = std::sqrt(1 + r[2][2] - r[0][0] - r[1][1]) * 2;
        q[3] = (r[1][0] - r[0][1]) / s;
        q[0] = (r[0][2] + r[2][0]) / s;
        q[1] = (r[1][2] + r[2][1]) / s;
        q[2] = s / 4;
    }
    const double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; i++)
        q[i] /= n;
    return b;
}

// The bone's matrix without its scale (what the DS multiplies in), as a Mat4.
Mat4 boneMatrixOf(const BonePlace &b)
{
    const double x = b.rotation[0], y = b.rotation[1], z = b.rotation[2], w = b.rotation[3];
    return {1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y), 0,
            2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x), 0,
            2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y), 0,
            b.position[0], b.position[1], b.position[2], 1};
}

// Stored as the DS reads it: positions divided by 2^shift, 4.12, 16 bits.
BonePose storedPose(const BonePlace &b, int shift)
{
    BonePose p{};
    const double toRaw = 4096.0 / double(1 << shift);
    for (int a = 0; a < 3; a++)
        p.position[a] = int16_t(std::clamp<long>(std::lround(b.position[a] * toRaw), -32768, 32767));
    for (int a = 0; a < 4; a++)
        p.rotation[a] = int16_t(std::clamp<long>(std::lround(b.rotation[a] * 4096), -32768, 32767));
    return p;
}

// --- What the converter gathers before packing ---

struct Corner // one corner of one triangle, as read
{
    Vec3 position{};
    Vec3 normal{};
    double uv[2] = {0, 0};
    double rgba[4] = {1, 1, 1, 1};
    bool hasNormal = false;
    int bone = 0; // skinned: the skin's joint it follows (its position and normal are in its space)
};

struct SurfaceBuild
{
    const cgltf_mesh *mesh = nullptr;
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
    int32_t bone;    // skinned: its bone (0 for a rigid mesh)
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

    // Skins and animations (3D-14).
    bool isSkinned(const cgltf_mesh *mesh) const { return skin_ && skinnedMeshes_.count(mesh); }
    bool leftOut(const cgltf_node &node) const; // from the node walk: bones, skinned meshes, bare armatures
    bool affectsBones(const cgltf_node *node) const;
    bool prepareSkin(ConvertedModel &out);
    void toBoneSpace(std::vector<SurfaceBuild> &surfaces) const;
    void sampleAnimations(std::vector<std::vector<std::vector<BonePlace>>> &frames, ConvertedModel &out);
    std::vector<BonePlace> placeBones();
    void addSkeletonNodes(json &nodes, std::set<std::string> &siblings, bool animated);

    std::string name_, path_;
    const ModelImportSettings &settings_;
    std::vector<std::string> &errors_, &warnings_;
    std::set<std::string> warned_;
    const cgltf_data *data_ = nullptr;
    cgltf_data *sampled_ = nullptr; // the same, its nodes' transforms set while animations are sampled

    const cgltf_skin *skin_ = nullptr;
    std::string skeletonName_;
    std::map<const cgltf_node *, int> jointIndex_;
    std::set<const cgltf_mesh *> skinnedMeshes_;
    std::vector<const cgltf_node *> skinnedNodes_; // in the order met
    std::vector<Mat4> vertexToBone_;               // per bone: mesh space -> the bone's stored space
    std::vector<BonePlace> rest_;
    int skeletonShift_ = 0;
    std::map<const cgltf_mesh *, std::vector<SurfaceBuild>> skinnedBuilds_;
    int multiBoneVertices_ = 0;

    // Collision (3D-19): Godot's import hints, a node named "...-col" (drawn and collides) or
    // "...-colonly" (collides only, its mesh not drawn).
    enum class CollisionHint { None, Col, ColOnly };
    static CollisionHint collisionHint(const cgltf_node &node);
    static std::string withoutHint(const cgltf_node &node); // the node's name without the suffix
    const std::string &meshName(const cgltf_mesh *mesh);   // named on first use, drawn or not
    std::vector<const cgltf_mesh *> collisionMeshes_;       // in the order first met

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

Converter::CollisionHint Converter::collisionHint(const cgltf_node &node)
{
    const std::string name = node.name ? node.name : "";
    auto endsWith = [&](const std::string &suffix) {
        return name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    return endsWith("-colonly") ? CollisionHint::ColOnly : endsWith("-col") ? CollisionHint::Col : CollisionHint::None;
}

std::string Converter::withoutHint(const cgltf_node &node)
{
    const std::string name = node.name ? node.name : "";
    switch (collisionHint(node))
    {
    case CollisionHint::ColOnly: return name.substr(0, name.size() - 8);
    case CollisionHint::Col: return name.substr(0, name.size() - 4);
    case CollisionHint::None: break;
    }
    return name;
}

const std::string &Converter::meshName(const cgltf_mesh *mesh)
{
    auto it = meshNames_.find(mesh);
    if (it == meshNames_.end())
    {
        const std::string base = cleanName(mesh->name, "mesh_" + std::to_string(meshNames_.size() + 1));
        it = meshNames_.emplace(mesh, name_ + "/" + uniqueName(takenMeshNames_, base)).first;
    }
    return it->second;
}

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
    if (node.skin && node.mesh)
    {
        if (!skin_)
            skin_ = node.skin;
        if (node.skin == skin_)
        {
            skinnedMeshes_.insert(node.mesh);
            skinnedNodes_.push_back(&node);
        }
        else
            warnOnce("only one skin (armature) per model is converted: mesh node '" +
                     std::string(node.name ? node.name : "") + "' is left out");
    }
    if (node.mesh && node.mesh->weights_count)
        warnOnce("morph targets (shape keys) aren't converted: the mesh is drawn in its base shape");
    const CollisionHint hint = collisionHint(node);
    if (node.mesh && hint != CollisionHint::None)
    {
        if (node.skin)
            warnOnce("collision node '" + std::string(node.name) + "' is skinned: collision meshes don't bend, left out");
        else if (std::find(collisionMeshes_.begin(), collisionMeshes_.end(), node.mesh) == collisionMeshes_.end())
        {
            collisionMeshes_.push_back(node.mesh);
            meshName(node.mesh);
        }
    }
    if (const cgltf_mesh *mesh = node.mesh;
        mesh && hint != CollisionHint::ColOnly && std::find(meshes_.begin(), meshes_.end(), mesh) == meshes_.end())
    {
        meshes_.push_back(mesh);
        meshName(mesh);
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

// The image's name as the glTF file holds it (Blender's image name), else its file's; "" for neither.
// The import settings' "textures" are keyed by it.
std::string imageFileName(const cgltf_image *image)
{
    if (image->name && *image->name)
        return image->name;
    if (image->uri && std::strncmp(image->uri, "data:", 5) != 0)
        return fs::path(image->uri).stem().string();
    return "";
}

std::string Converter::textureName(const cgltf_image *image)
{
    auto found = imageNames_.find(image);
    if (found != imageNames_.end())
        return found->second;
    const std::string fileName = imageFileName(image);
    std::string base = fileName.empty() ? "" : cleanName(fileName.c_str(), "");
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
    const bool skinned = isSkinned(&mesh);
    const double k = skinned ? 1.0 : settings_.scale; // a skinned mesh's scale is in its bones (toBoneSpace)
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
            surfaces.push_back(SurfaceBuild{&mesh, p.material, {}, false, false});
            surface = surfaces.end() - 1;
        }
        const cgltf_accessor *normals = attribute(p, cgltf_attribute_type_normal);
        const cgltf_accessor *uvs = attribute(p, cgltf_attribute_type_texcoord);
        const cgltf_accessor *colours = attribute(p, cgltf_attribute_type_color);
        const cgltf_accessor *joints = skinned ? attribute(p, cgltf_attribute_type_joints) : nullptr;
        const cgltf_accessor *weights = skinned ? attribute(p, cgltf_attribute_type_weights) : nullptr;
        surface->hasUv = surface->hasUv || uvs;
        surface->hasColour = surface->hasColour || colours;
        std::set<uint32_t> counted; // vertices already counted as following several bones
        for (uint32_t index : tris)
        {
            Corner c;
            float v[4] = {0, 0, 0, 1};
            cgltf_accessor_read_float(positions, index, v, 3);
            c.position = {v[0] * k, v[1] * k, v[2] * k};
            if (joints && weights)
            {
                // The heaviest bone (the DS moves a vertex with one).
                cgltf_uint j[4] = {0, 0, 0, 0};
                float w[4] = {0, 0, 0, 0};
                cgltf_accessor_read_uint(joints, index, j, 4);
                cgltf_accessor_read_float(weights, index, w, 4);
                int heaviest = 0, used = 0;
                for (int i = 0; i < 4; i++)
                {
                    if (w[i] > w[heaviest])
                        heaviest = i;
                    if (w[i] > 0.01f)
                        used++;
                }
                c.bone = int(j[heaviest]) < int(skin_->joints_count) ? int(j[heaviest]) : 0;
                if (used > 1 && counted.insert(index).second)
                    multiBoneVertices_++;
            }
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

// One surface's commands: quad strips, the quads no strip took, triangle strips, then the triangles
// no strip took.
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
        v.bone = c.bone;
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
    QuadRuns quadRuns;
    std::vector<uint32_t> triangles = remap;
    if (settings_.quads)
    {
        std::vector<QuadCornerInfo> info(unique);
        for (size_t i = 0; i < corners.size(); i++)
        {
            const Corner &c = build.corners[i];
            info[remap[i]] = {c.position, {c.uv[0], c.uv[1]}, c.bone};
        }
        QuadPairing pairing = pairQuads(remap, info);
        quadRuns = makeQuadStrips(pairing.quads);
        triangles = std::move(pairing.triangles);
    }
    const StripRuns runs = makeStrips(triangles, unique);

    int stripVertices = 0;
    for (const auto &s : runs.strips)
        stripVertices += int(s.size());
    for (const auto &s : quadRuns.strips)
        stripVertices += int(s.size());
    const int vertexCount = stripVertices + int(runs.triangles.size()) + int(quadRuns.quads.size());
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
    const bool skinned = isSkinned(build.mesh);
    const int firstSlot = skinned ? 31 - int(skin_->joints_count) : 0;
    auto vertex = [&](uint32_t index) {
        const PackedVertex &v = vertices[index];
        // Skinned: the bone's matrix before its vertices. The DS lights a vertex when its normal
        // arrives, with the matrix then current: after a restore the normal is sent again.
        const bool newBone = skinned && (first || v.bone != last.bone);
        if (newBone)
            w.add(GxCommand::MatrixRestore, {uint32_t(firstSlot + v.bone)});
        if (colours && (first || v.colour != last.colour))
            w.add(GxCommand::Color, {v.colour});
        if (!colours && (first || newBone || v.normal != last.normal))
            w.add(GxCommand::Normal, {v.normal});
        if (build.hasUv && (first || v.uv[0] != last.uv[0] || v.uv[1] != last.uv[1]))
            w.texCoord(v.uv[0], v.uv[1]);
        w.add(GxCommand::Vertex16, {gxVertex16XY(v.position[0], v.position[1]), gxVertex16Z(v.position[2])});
        last = v;
        first = false;
    };
    for (const auto &strip : quadRuns.strips)
    {
        w.begin(GxPrimitive::QuadStrip);
        for (uint32_t i : strip)
            vertex(i);
        w.end();
        out.quadStrips++;
        out.stripQuads += (int(strip.size()) - 2) / 2;
    }
    if (!quadRuns.quads.empty())
    {
        w.begin(GxPrimitive::Quads);
        for (uint32_t i : quadRuns.quads)
            vertex(i);
        w.end();
        out.listQuads = int(quadRuns.quads.size()) / 4;
    }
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
    const bool skinned = isSkinned(&mesh);
    std::vector<SurfaceBuild> surfaces;
    if (skinned)
        surfaces = skinnedBuilds_[&mesh]; // gathered, given normals and moved to bone space by prepareSkin
    else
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
    if (!skinned)
        makeNormals(surfaces);

    double extent = 0;
    for (int a = 0; a < 3; a++)
    {
        out.boundsMin[a] = INFINITY;
        out.boundsMax[a] = -INFINITY;
    }
    std::vector<Mat4> restBones;
    for (const BonePlace &b : rest_)
        restBones.push_back(boneMatrixOf(b));
    for (const SurfaceBuild &s : surfaces)
        for (const Corner &c : s.corners)
        {
            const Vec3 placed = skinned ? transformPoint(restBones[c.bone], c.position) : c.position; // bounds: rest pose
            for (int a = 0; a < 3; a++)
            {
                extent = std::max(extent, std::abs(c.position[a]));
                out.boundsMin[a] = std::min(out.boundsMin[a], placed[a]);
                out.boundsMax[a] = std::max(out.boundsMax[a], placed[a]);
            }
        }
    if (skinned)
    {
        out.scaleShift = skeletonShift_; // the skeleton's: its poses are stored at the same scale
        out.boneCount = int(skin_->joints_count);
    }
    else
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
// --- Skins and animations (3D-14) ---

// Left out of the node walk: bones (they're the Skeleton3D's), skinned meshes (they go under it),
// and a node holding nothing else (Blender's armature object).
bool Converter::leftOut(const cgltf_node &node) const
{
    if (!skin_)
        return false;
    if (jointIndex_.count(&node) || node.skin)
        return true;
    if (node.mesh || node.children_count == 0)
        return false;
    for (size_t i = 0; i < node.children_count; i++)
        if (!leftOut(*node.children[i]))
            return false;
    return true;
}

// A bone or an ancestor of one: animating it moves the bones.
bool Converter::affectsBones(const cgltf_node *node) const
{
    if (!skin_)
        return false;
    for (size_t i = 0; i < skin_->joints_count; i++)
        for (const cgltf_node *n = skin_->joints[i]; n; n = n->parent)
            if (n == node)
                return true;
    return false;
}

// Every bone in the model's space, as the nodes' transforms place them now.
std::vector<BonePlace> Converter::placeBones()
{
    const Mat4 frame = modelFrame(settings_);
    std::vector<BonePlace> out;
    for (size_t i = 0; i < skin_->joints_count; i++)
    {
        float world[16];
        cgltf_node_transform_world(skin_->joints[i], world);
        out.push_back(bonePlaceOf(multiply(frame, mat4Of(world))));
    }
    return out;
}

// The rest pose, each bone's vertex transform, and the skinned meshes gathered in their bones'
// spaces. A vertex is stored as scale x inverse bind x its position, so that the bone's matrix
// without scale (rotation and position: all a BonePose holds) puts it back in the model.
bool Converter::prepareSkin(ConvertedModel &out)
{
    (void)out;
    const int bones = int(skin_->joints_count);
    if (bones > SkeletonData::MAX_BONES)
    {
        error("the armature has " + std::to_string(bones) + " bones; the DS poses at most " +
              std::to_string(SkeletonData::MAX_BONES) + " (one matrix stack slot each): remove or merge bones in Blender");
        return false;
    }
    rest_ = placeBones();
    vertexToBone_.clear();
    for (int i = 0; i < bones; i++)
    {
        Mat4 m = identity4();
        if (skin_->inverse_bind_matrices)
        {
            float ibm[16];
            cgltf_accessor_read_float(skin_->inverse_bind_matrices, size_t(i), ibm, 16);
            m = mat4Of(ibm);
        }
        for (int c = 0; c < 4; c++)
            for (int r = 0; r < 3; r++)
                m[c * 4 + r] *= rest_[i].scale;
        vertexToBone_.push_back(m);
    }
    for (const cgltf_mesh *mesh : meshes_)
        if (isSkinned(mesh))
        {
            std::vector<SurfaceBuild> &surfaces = skinnedBuilds_[mesh];
            gather(*mesh, surfaces);
            makeNormals(surfaces); // in the mesh's own space, where the triangles meet
            toBoneSpace(surfaces);
        }
    if (multiBoneVertices_ > 0)
        warning(std::to_string(multiBoneVertices_) + " vertices follow several bones; each keeps its heaviest (the "
                "DS moves a vertex with one bone), so joints crease instead of bending smoothly");
    return true;
}

void Converter::toBoneSpace(std::vector<SurfaceBuild> &surfaces) const
{
    for (SurfaceBuild &s : surfaces)
        for (Corner &c : s.corners)
        {
            const Mat4 &m = vertexToBone_[c.bone];
            c.position = transformPoint(m, c.position);
            c.normal = normalised(transformDirection(m, c.normal));
        }
}

namespace {

// One channel's value at time t (glTF's step, linear or cubic spline), into out (3 or 4 numbers).
void sampleChannel(const cgltf_animation_channel &channel, double t, float out[4])
{
    const cgltf_animation_sampler &s = *channel.sampler;
    const int components = channel.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
    const bool cubic = s.interpolation == cgltf_interpolation_type_cubic_spline;
    auto time = [&](size_t i) {
        float v = 0;
        cgltf_accessor_read_float(s.input, i, &v, 1);
        return double(v);
    };
    auto read = [&](size_t key, int part, float *v) { // part: 0 in-tangent, 1 value, 2 out-tangent (cubic)
        cgltf_accessor_read_float(s.output, cubic ? key * 3 + size_t(part) : key, v, size_t(components));
    };
    const size_t count = s.input->count;
    size_t k = 0;
    while (k + 1 < count && time(k + 1) <= t)
        k++;
    if (count == 1 || k + 1 >= count || t <= time(0) || s.interpolation == cgltf_interpolation_type_step)
    {
        read(t <= time(0) ? 0 : k, 1, out);
        return;
    }
    const double t0 = time(k), t1 = time(k + 1), dt = t1 - t0;
    const double u = dt > 0 ? (t - t0) / dt : 0;
    float a[4] = {0, 0, 0, 0}, b[4] = {0, 0, 0, 0};
    read(k, 1, a);
    read(k + 1, 1, b);
    if (cubic)
    {
        float outTangent[4] = {0, 0, 0, 0}, inTangent[4] = {0, 0, 0, 0};
        read(k, 2, outTangent);
        read(k + 1, 0, inTangent);
        const double u2 = u * u, u3 = u2 * u;
        const double h00 = 2 * u3 - 3 * u2 + 1, h10 = u3 - 2 * u2 + u, h01 = -2 * u3 + 3 * u2, h11 = u3 - u2;
        for (int i = 0; i < components; i++)
            out[i] = float(h00 * a[i] + h10 * dt * outTangent[i] + h01 * b[i] + h11 * dt * inTangent[i]);
    }
    else if (components == 4) // rotations: spherical, the shorter way
    {
        double dot = 0;
        for (int i = 0; i < 4; i++)
            dot += double(a[i]) * b[i];
        const double sign = dot < 0 ? -1 : 1;
        dot = std::abs(dot);
        double wa = 1 - u, wb = u;
        if (dot < 0.9995)
        {
            const double angle = std::acos(dot), sine = std::sin(angle);
            wa = std::sin((1 - u) * angle) / sine;
            wb = std::sin(u * angle) / sine;
        }
        for (int i = 0; i < 4; i++)
            out[i] = float(wa * a[i] + wb * sign * b[i]);
    }
    else
        for (int i = 0; i < components; i++)
            out[i] = float(a[i] + (b[i] - a[i]) * u);
    if (components == 4)
    {
        const double n = std::sqrt(double(out[0]) * out[0] + double(out[1]) * out[1] + double(out[2]) * out[2] +
                                   double(out[3]) * out[3]);
        for (int i = 0; i < 4 && n > 0; i++)
            out[i] = float(out[i] / n);
    }
}

} // namespace

// Every animation that moves the bones, sampled at animationFps: frames[a][f] is animation a's
// bones at sample f. The animations' entries (without poses: stored once the scale is known) go to out.
void Converter::sampleAnimations(std::vector<std::vector<std::vector<BonePlace>>> &frames, ConvertedModel &out)
{
    struct SavedTransform
    {
        float translation[3], rotation[4], scale[3];
        cgltf_bool hasTranslation, hasRotation, hasScale;
    };
    std::vector<SavedTransform> saved(sampled_->nodes_count);
    for (size_t i = 0; i < sampled_->nodes_count; i++)
    {
        const cgltf_node &n = sampled_->nodes[i];
        SavedTransform &s = saved[i];
        std::memcpy(s.translation, n.translation, sizeof s.translation);
        std::memcpy(s.rotation, n.rotation, sizeof s.rotation);
        std::memcpy(s.scale, n.scale, sizeof s.scale);
        s.hasTranslation = n.has_translation;
        s.hasRotation = n.has_rotation;
        s.hasScale = n.has_scale;
    }
    auto restore = [&] {
        for (size_t i = 0; i < sampled_->nodes_count; i++)
        {
            cgltf_node &n = sampled_->nodes[i];
            const SavedTransform &s = saved[i];
            std::memcpy(n.translation, s.translation, sizeof s.translation);
            std::memcpy(n.rotation, s.rotation, sizeof s.rotation);
            std::memcpy(n.scale, s.scale, sizeof s.scale);
            n.has_translation = s.hasTranslation;
            n.has_rotation = s.hasRotation;
            n.has_scale = s.hasScale;
        }
    };

    std::set<std::string> taken;
    std::set<std::string> markersUsed; // the "markers" keys that named an animation
    const int fps = settings_.animationFps;
    for (size_t ai = 0; ai < sampled_->animations_count; ai++)
    {
        const cgltf_animation &animation = sampled_->animations[ai];
        std::vector<const cgltf_animation_channel *> channels;
        double duration = 0;
        for (size_t ci = 0; ci < animation.channels_count; ci++)
        {
            const cgltf_animation_channel &ch = animation.channels[ci];
            if (!ch.target_node || !ch.sampler || !ch.sampler->input || !ch.sampler->input->count)
                continue;
            if (ch.target_path == cgltf_animation_path_type_weights)
            {
                warnOnce("shape key (morph target) animation isn't converted");
                continue;
            }
            if (!affectsBones(ch.target_node))
            {
                warnOnce("animations of objects that aren't bones aren't converted ('" +
                         std::string(ch.target_node->name ? ch.target_node->name : "") + "')");
                continue;
            }
            channels.push_back(&ch);
            float last = 0;
            cgltf_accessor_read_float(ch.sampler->input, ch.sampler->input->count - 1, &last, 1);
            duration = std::max(duration, double(last));
        }
        if (channels.empty())
            continue;

        ConvertedAnimation converted;
        const std::string base = cleanName(animation.name, "animation_" + std::to_string(ai + 1));
        converted.name = name_ + "/" + uniqueName(taken, base);
        converted.skeleton = skeletonName_;
        converted.boneCount = int(skin_->joints_count);
        converted.fps = fps;
        const auto &once = settings_.playOnce;
        converted.loop = std::find(once.begin(), once.end(), base) == once.end() &&
                         !(animation.name && std::find(once.begin(), once.end(), animation.name) != once.end());
        const long samples = std::lround(duration * fps);
        converted.frameCount = int(converted.loop ? std::max(1L, samples) : samples + 1);
        for (const std::string &key : {base, std::string(animation.name ? animation.name : "")})
            if (auto found = settings_.markers.find(key); found != settings_.markers.end() && !markersUsed.count(key))
            {
                markersUsed.insert(key);
                for (const ModelImportSettings::MarkerSetting &m : found->second)
                {
                    if (m.seconds > duration + 1e-4)
                    {
                        error("marker '" + m.name + "' of '" + base + "' at " + std::to_string(m.seconds) +
                              " s is past its end (" + std::to_string(duration) + " s)");
                        continue;
                    }
                    // A looping animation's end is its start again.
                    const double frame = m.seconds >= duration && converted.loop ? 0.0 : m.seconds * fps;
                    converted.markers.push_back({m.name, int32_t(std::lround(frame * 4096))});
                }
                std::stable_sort(converted.markers.begin(), converted.markers.end(),
                                 [](const auto &a, const auto &b) { return a.frameRaw < b.frameRaw; });
            }

        std::vector<std::vector<BonePlace>> &sampled = frames.emplace_back();
        for (int f = 0; f < converted.frameCount; f++)
        {
            const double t = std::min(double(f) / fps, duration);
            restore();
            for (const cgltf_animation_channel *ch : channels)
            {
                float v[4] = {0, 0, 0, 1};
                sampleChannel(*ch, t, v);
                cgltf_node &n = *ch->target_node;
                if (ch->target_path == cgltf_animation_path_type_translation)
                {
                    std::memcpy(n.translation, v, sizeof n.translation);
                    n.has_translation = 1;
                }
                else if (ch->target_path == cgltf_animation_path_type_rotation)
                {
                    std::memcpy(n.rotation, v, sizeof n.rotation);
                    n.has_rotation = 1;
                }
                else if (ch->target_path == cgltf_animation_path_type_scale)
                {
                    std::memcpy(n.scale, v, sizeof n.scale);
                    n.has_scale = 1;
                }
            }
            sampled.push_back(placeBones());
            for (size_t b = 0; b < rest_.size(); b++)
                if (std::abs(sampled.back()[b].scale - rest_[b].scale) > 0.01 * rest_[b].scale)
                    warnOnce("animation '" + base + "' scales bones: bone scale isn't animated on the DS (the rest "
                             "pose's is kept)");
        }
        out.animations.push_back(std::move(converted));
    }
    restore();
    for (const auto &[animationName, markers] : settings_.markers)
        if (!markersUsed.count(animationName))
            error("'markers': no animation '" + animationName + "'");
}

void Converter::addSkeletonNodes(json &nodes, std::set<std::string> &siblings, bool animated)
{
    const std::string skeleton = uniqueName(siblings, "Skeleton3D");
    nodes.push_back(json{{"name", skeleton}, {"type", "Skeleton3D"}, {"parent", "."},
                         {"props", json{{"bones", skeletonName_}}}});
    std::set<std::string> children;
    for (const cgltf_node *node : skinnedNodes_)
    {
        if (!included(*node))
            continue;
        const bool hasMesh = meshPolygons_.count(node->mesh) && meshPolygons_[node->mesh] >= 0;
        json entry = json{{"name", uniqueName(children, cleanName(node->name, "Mesh"))},
                          {"type", hasMesh ? "MeshInstance3D" : "Node3D"}, {"parent", skeleton}};
        if (hasMesh)
            entry["props"] = json{{"mesh", meshNames_[node->mesh]}};
        nodes.push_back(entry);
    }
    if (animated)
        nodes.push_back(json{{"name", uniqueName(siblings, "AnimationPlayer")}, {"type", "AnimationPlayer"},
                             {"parent", "."}, {"props", json{{"skeleton", "../" + skeleton}, {"library", name_}}}});
}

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
    // The texture's own settings (import settings' "textures") over the model's.
    int maxSide = settings_.maxTextureSize;
    std::optional<TexelFormat> format = settings_.format3d;
    if (auto own = settings_.textures.find(imageFileName(&image)); own != settings_.textures.end())
    {
        maxSide = own->second.maxTextureSize.value_or(maxSide);
        format = own->second.format3d ? own->second.format3d : format;
    }
    // Resampled to powers of two: each texel the average of the image's pixels it covers
    // (colours weighted by alpha, so transparent pixels don't darken the edges).
    const int tw = textureSide(int(w), maxSide), th = textureSide(int(h), maxSide);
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
                std::to_string(maxSide) + ", powers of two)");
    if (!bakeArtTiming(art, textureName, path_, out, errors_))
        return false;
    BakedTexture3D t3;
    if (!bakeTexture3D(art, format, path_ + " (" + textureName + ")", t3, errors_, warnings_))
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
    if (leftOut(node))
    {
        if (jointIndex_.count(&node))
            for (size_t i = 0; i < node.children_count; i++)
                if (!jointIndex_.count(node.children[i]) && included(*node.children[i]))
                    warnOnce("objects parented to bones aren't converted yet ('" +
                             std::string(node.children[i]->name ? node.children[i]->name : "") + "')");
        for (size_t i = 0; i < node.children_count; i++) // an armature: its bones' children, as above
            if (!jointIndex_.count(&node))
                addNode(*node.children[i], parentPath, atRoot, nodes, siblings);
        return;
    }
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

    const std::string bareName = withoutHint(node);
    const std::string name = uniqueName(siblings, cleanName(bareName.empty() ? nullptr : bareName.c_str(), "Node"));
    const CollisionHint hint = node.mesh && std::find(collisionMeshes_.begin(), collisionMeshes_.end(), node.mesh) !=
                                                 collisionMeshes_.end()
                                   ? collisionHint(node)
                                   : CollisionHint::None;
    const bool hasMesh = hint != CollisionHint::ColOnly && node.mesh && meshPolygons_.count(node.mesh) &&
                         meshPolygons_[node.mesh] >= 0;
    const json collisionProps = json{{"shape", "Mesh"}, {"collisionMesh", hint != CollisionHint::None ? meshNames_[node.mesh] : ""}};
    json entry = json::object();
    entry["name"] = name;
    entry["type"] = hint == CollisionHint::ColOnly ? "StaticBody3D" : hasMesh ? "MeshInstance3D" : "Node3D";
    entry["parent"] = parentPath;
    json props = hint == CollisionHint::ColOnly ? collisionProps : json::object();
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
    if (hint == CollisionHint::Col) // drawn and collides: a StaticBody3D child in the same place
        nodes.push_back(json{{"name", uniqueName(children, "StaticBody3D")},
                             {"type", "StaticBody3D"},
                             {"parent", path},
                             {"props", collisionProps}});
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
    sampled_ = data;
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

    // The skin's skeleton, and whether any animation moves it (the scene needs both, even for names).
    bool animated = false;
    if (skin_)
    {
        const char *armature = skin_->name ? skin_->name
                               : skin_->joints_count && skin_->joints[0]->parent ? skin_->joints[0]->parent->name
                                                                               : nullptr;
        skeletonName_ = name_ + "/" + cleanName(armature, "Skeleton");
        for (size_t i = 0; i < skin_->joints_count; i++)
            jointIndex_[skin_->joints[i]] = int(i);
        for (size_t a = 0; a < data->animations_count; a++)
            for (size_t c = 0; c < data->animations[a].channels_count; c++)
                animated = animated || affectsBones(data->animations[a].channels[c].target_node);
    }
    else if (data->animations_count)
        warnOnce("animations are converted only for a skinned mesh (an armature); object animation isn't");

    // Materials and textures named in first-use order, so names don't depend on the parts made.
    for (const cgltf_material *m : materials_)
        convertMaterial(*m, out);
    for (const cgltf_image *image : images_)
        out.textureNames.push_back(textureName(image));
    for (const cgltf_mesh *mesh : meshes_)
        out.meshNames.push_back(meshNames_[mesh]);
    for (const cgltf_mesh *mesh : collisionMeshes_)
        out.collisionMeshNames.push_back(meshNames_[mesh]);

    const size_t errorsBefore = errors_.size();
    // A texture setting that names no image is a typo or a renamed image: its texture would get the
    // model's settings without a word.
    for (const auto &[settingName, setting] : settings_.textures)
        if (std::none_of(images_.begin(), images_.end(),
                         [&](const cgltf_image *image) { return imageFileName(image) == settingName; }))
        {
            std::string known;
            for (const cgltf_image *image : images_)
                known += (known.empty() ? "" : ", ") + imageFileName(image);
            error("import settings' \"textures\": '" + settingName + "' names no image of the model (" +
                  (known.empty() ? "it has none" : "its images: " + known) + ")");
        }
    if (parts != ModelParts::Names && skin_)
    {
        if (!prepareSkin(out))
            return false;
        std::vector<std::vector<std::vector<BonePlace>>> frames;
        sampleAnimations(frames, out);
        // One scale for the skeleton and its meshes: every vertex (in its bone's space) and every
        // bone position, in every frame, within 1.3.12 once divided by 2^shift.
        double extent = 0;
        for (const auto &[mesh, surfaces] : skinnedBuilds_)
            for (const SurfaceBuild &s : surfaces)
                for (const Corner &c : s.corners)
                    for (double v : c.position)
                        extent = std::max(extent, std::abs(v));
        auto measure = [&](const std::vector<BonePlace> &bones) {
            for (const BonePlace &b : bones)
                for (double v : b.position)
                    extent = std::max(extent, std::abs(v));
        };
        measure(rest_);
        for (const auto &animation : frames)
            for (const auto &bones : animation)
                measure(bones);
        while (extent / double(1 << skeletonShift_) > VERTEX_LIMIT)
            skeletonShift_++;

        ConvertedSkeleton skeleton;
        skeleton.name = skeletonName_;
        skeleton.scaleShift = skeletonShift_;
        for (size_t i = 0; i < skin_->joints_count; i++)
        {
            const cgltf_node *joint = skin_->joints[i];
            skeleton.boneNames.push_back(joint->name ? joint->name : "Bone" + std::to_string(i));
            const cgltf_node *p = joint->parent;
            while (p && !jointIndex_.count(p))
                p = p->parent;
            skeleton.parents.push_back(p ? jointIndex_[p] : -1);
            skeleton.rest.push_back(storedPose(rest_[i], skeletonShift_));
        }
        out.skeletons.push_back(std::move(skeleton));
        for (size_t a = 0; a < frames.size(); a++)
        {
            ConvertedAnimation &animation = out.animations[a];
            for (size_t f = 0; f < frames[a].size(); f++)
                for (size_t b = 0; b < frames[a][f].size(); b++)
                {
                    BonePlace place = frames[a][f][b];
                    if (f > 0) // each rotation on the same side as the sample before (q and -q are one turn)
                    {
                        const double *before = frames[a][f - 1][b].rotation;
                        double dot = 0;
                        for (int i = 0; i < 4; i++)
                            dot += before[i] * place.rotation[i];
                        if (dot < 0)
                            for (double &q : frames[a][f][b].rotation)
                                q = -q;
                        place = frames[a][f][b];
                    }
                    animation.poses.push_back(storedPose(place, skeletonShift_));
                }
            out.report.animationBytes += int(animation.poses.size() * sizeof(BonePose));
        }
        out.report.bones = int(skin_->joints_count);
        out.report.animations = int(out.animations.size());
    }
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
        for (const cgltf_mesh *mesh : collisionMeshes_)
        {
            // The triangles' corners in the mesh's metres (import scale applied), whatever the material.
            std::vector<SurfaceBuild> surfaces;
            gather(*mesh, surfaces);
            std::vector<std::array<double, 3>> corners;
            for (const SurfaceBuild &s : surfaces)
                for (const Corner &c : s.corners)
                    corners.push_back(c.position);
            ConvertedCollisionMesh converted;
            std::string problem;
            if (buildCollisionMesh(meshNames_[mesh], corners, converted, problem))
            {
                // Past DL_NEAR_PIECES the DS panics on the step that gets there: say so now, and where.
                const CollisionBodySize &body = settings_.collisionBody;
                const BusiestBodyPlace busiest = mostTrianglesNearABody(converted, body);
                out.report.collisionTrianglesNearABody =
                    std::max(out.report.collisionTrianglesNearABody, busiest.triangles);
                if (busiest.triangles > DL_NEAR_PIECES)
                {
                    char text[512];
                    std::snprintf(text, sizeof text,
                                  "collision mesh '%s': up to %d triangles near one body, centred at (%.1f, %.1f, "
                                  "%.1f) m in the model; the engine takes %d (Project Settings > Engine limits > Pieces "
                                  "near a body) and panics past it. Use fewer, larger triangles there, raise that limit, or set \"collisionBody\" in the import "
                                  "settings if the body isn't %.2f m wide, %.2f m tall, moving %.2f m a frame",
                                  converted.name.c_str(), busiest.triangles, busiest.centre[0], busiest.centre[1],
                                  busiest.centre[2], DL_NEAR_PIECES, body.radius * 2, body.height, body.move);
                    error(text);
                }
                out.report.collisionBytes += converted.bytes();
                out.collisionMeshes.push_back(std::move(converted));
            }
            else
                error(problem);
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
    if (skin_)
        addSkeletonNodes(nodes, siblings, animated);
    std::function<void(const cgltf_node &)> count = [&](const cgltf_node &n) {
        if (!included(n))
            return;
        if (n.mesh && collisionHint(n) != CollisionHint::ColOnly && meshPolygons_.count(n.mesh) &&
            meshPolygons_[n.mesh] > 0)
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

namespace {

// Directed edge (from, to) -> the face (triangle or quad) that runs along it, or -1 when two faces
// run along it the same way (a fold or a duplicate): such an edge joins nothing.
using EdgeOwners = std::map<std::pair<uint32_t, uint32_t>, int64_t>;

EdgeOwners edgeOwners(const std::vector<uint32_t> &faces, int sides)
{
    EdgeOwners owners;
    for (size_t f = 0; f * sides < faces.size(); f++)
        for (int e = 0; e < sides; e++)
        {
            const auto [it, added] =
                owners.try_emplace({faces[f * sides + e], faces[f * sides + (e + 1) % sides]}, int64_t(f));
            if (!added)
                it->second = -1;
        }
    return owners;
}

int64_t ownerOf(const EdgeOwners &owners, uint32_t from, uint32_t to)
{
    const auto it = owners.find({from, to});
    return it == owners.end() ? -1 : it->second;
}

double dot(const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// How far a texture coordinate may stray from one mapping across the quad: half a texel of the
// largest texture (1024).
constexpr double QUAD_UV_TOLERANCE = 1.0 / 2048;

// Whether quad a, b, c, d (counter-clockwise; triangles a-b-c and a-c-d) may be drawn as one
// polygon; its bend (1 - the cosine of the angle between the triangles) in `bend`.
bool drawableAsQuad(const std::array<uint32_t, 4> &q, const std::vector<QuadCornerInfo> &vertices, double &bend)
{
    const QuadCornerInfo &a = vertices[q[0]], &b = vertices[q[1]], &c = vertices[q[2]], &d = vertices[q[3]];
    if (a.bone != b.bone || a.bone != c.bone || a.bone != d.bone)
        return false;
    const Vec3 ab = sub(b.position, a.position), ac = sub(c.position, a.position), ad = sub(d.position, a.position);
    const Vec3 n1 = cross(ab, ac), n2 = cross(ac, ad);
    const double l1 = length(n1), l2 = length(n2);
    if (l1 <= 0 || l2 <= 0)
        return false;
    const double cosine = dot(n1, n2) / (l1 * l2);
    if (cosine < std::cos(MAX_QUAD_BEND_DEGREES * 3.14159265358979323846 / 180))
        return false;
    bend = 1 - cosine;

    // Strictly convex: every corner turns the same way as the face. The DS fills a polygon between
    // one left and one right edge, so a concave quad is filled wrongly; a straight corner (three
    // corners in a line) is refused too, as the DS decides the facing from the first three.
    const Vec3 normal = {n1[0] + n2[0], n1[1] + n2[1], n1[2] + n2[2]};
    for (int i = 0; i < 4; i++)
    {
        const Vec3 in = sub(vertices[q[(i + 1) % 4]].position, vertices[q[i]].position);
        const Vec3 out = sub(vertices[q[(i + 2) % 4]].position, vertices[q[(i + 1) % 4]].position);
        if (dot(cross(in, out), normal) <= 1e-6 * length(in) * length(out) * length(normal))
            return false;
    }

    // One texture mapping: d's coordinate is where a-b-c's mapping puts d (d = a + s ab + t ac, solved
    // in the least-squares sense since the quad may bend slightly). The DS interpolates across one
    // polygon, not along the diagonal, so another coordinate there would bend the texture.
    const double g11 = dot(ab, ab), g12 = dot(ab, ac), g22 = dot(ac, ac);
    const double det = g11 * g22 - g12 * g12;
    if (det <= 0)
        return false;
    const double r1 = dot(ab, ad), r2 = dot(ac, ad);
    const double s = (r1 * g22 - r2 * g12) / det, t = (r2 * g11 - r1 * g12) / det;
    for (int k = 0; k < 2; k++)
    {
        const double expected = a.uv[k] + s * (b.uv[k] - a.uv[k]) + t * (c.uv[k] - a.uv[k]);
        if (std::abs(expected - d.uv[k]) > QUAD_UV_TOLERANCE)
            return false;
    }
    return true;
}

} // namespace

QuadPairing pairQuads(const std::vector<uint32_t> &triangles, const std::vector<QuadCornerInfo> &vertices)
{
    const size_t count = triangles.size() / 3;
    const EdgeOwners owners = edgeOwners(triangles, 3);
    struct Candidate
    {
        bool fromOneQuad; // the triangles come one after the other in the file
        double bend;
        size_t first, second;
        std::array<uint32_t, 4> quad;
    };
    std::vector<Candidate> candidates;
    for (size_t t = 0; t < count; t++)
        for (int e = 0; e < 3; e++)
        {
            // The triangle as a, b, c with the shared edge c -> a; its neighbour runs a -> c.
            const uint32_t c = triangles[t * 3 + e], a = triangles[t * 3 + (e + 1) % 3],
                           b = triangles[t * 3 + (e + 2) % 3];
            const int64_t u = ownerOf(owners, a, c);
            if (u <= int64_t(t) || ownerOf(owners, c, a) != int64_t(t))
                continue; // each pair once, from its first triangle
            uint32_t d = a;
            for (int k = 0; k < 3; k++)
            {
                const uint32_t v = triangles[size_t(u) * 3 + k];
                if (v != a && v != c)
                    d = v;
            }
            Candidate candidate{size_t(u) == t + 1, 0, t, size_t(u), {a, b, c, d}};
            if (d != b && drawableAsQuad(candidate.quad, vertices, candidate.bend))
                candidates.push_back(candidate);
        }
    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate &x, const Candidate &y) {
        return x.fromOneQuad != y.fromOneQuad ? x.fromOneQuad : x.bend < y.bend;
    });

    std::vector<int64_t> quadOf(count, -1); // the candidate a triangle went into
    for (size_t i = 0; i < candidates.size(); i++)
        if (quadOf[candidates[i].first] < 0 && quadOf[candidates[i].second] < 0)
            quadOf[candidates[i].first] = quadOf[candidates[i].second] = int64_t(i);
    QuadPairing out;
    for (size_t t = 0; t < count; t++)
        if (quadOf[t] < 0)
            out.triangles.insert(out.triangles.end(), triangles.begin() + t * 3, triangles.begin() + t * 3 + 3);
        else if (candidates[size_t(quadOf[t])].first == t)
            out.quads.insert(out.quads.end(), candidates[size_t(quadOf[t])].quad.begin(),
                             candidates[size_t(quadOf[t])].quad.end());
    return out;
}

// A strip walks across opposite edges: quad a, b, c, d (turned so a is its corner `turn`) is
// followed by the quad running d -> c, turned to start there, and preceded by the one running b -> a.
// The strip sends a, b, then d, c for each quad (the hardware's order, as QuadRuns says).
QuadRuns makeQuadStrips(const std::vector<uint32_t> &quads)
{
    QuadRuns runs;
    const size_t count = quads.size() / 4;
    const EdgeOwners owners = edgeOwners(quads, 4);
    auto corner = [&](size_t q, int turn) { return quads[q * 4 + size_t(turn & 3)]; };
    // The quad running from -> to, and its turn that puts `from` first; -1: none.
    auto across = [&](uint32_t from, uint32_t to, int &turn) -> int64_t {
        const int64_t q = ownerOf(owners, from, to);
        for (int r = 0; q >= 0 && r < 4; r++)
            if (corner(size_t(q), r) == from)
            {
                turn = r;
                return q;
            }
        return -1;
    };
    std::vector<bool> used(count, false);
    std::vector<size_t> seen(count, 0); // the walk that last passed a quad (a ring must not loop)
    size_t walk = 0;
    // From quad q turned by `turn`, forward while the next quad is free: the quads passed.
    auto forward = [&](size_t q, int turn, std::vector<uint32_t> *strip) {
        walk++;
        size_t n = 0;
        for (;;)
        {
            seen[q] = walk;
            n++;
            if (strip)
            {
                used[q] = true;
                if (strip->empty())
                    strip->insert(strip->end(), {corner(q, turn), corner(q, turn + 1)});
                strip->insert(strip->end(), {corner(q, turn + 3), corner(q, turn + 2)});
            }
            int next = 0;
            const int64_t p = across(corner(q, turn + 3), corner(q, turn + 2), next);
            if (p < 0 || used[size_t(p)] || seen[size_t(p)] == walk)
                return n;
            q = size_t(p);
            turn = next;
        }
    };
    for (size_t start = 0; start < count; start++)
    {
        if (used[start])
            continue;
        // Along each of the quad's two directions: back to the free quad that begins the strip.
        size_t bestQuad = start, bestLength = 0;
        int bestTurn = 0;
        for (int axis = 0; axis < 2; axis++)
        {
            size_t q = start;
            int turn = axis;
            walk++;
            seen[q] = walk;
            for (;;)
            {
                int next = 0;
                const int64_t p = across(corner(q, turn + 1), corner(q, turn), next);
                if (p < 0 || used[size_t(p)] || seen[size_t(p)] == walk)
                    break;
                q = size_t(p);
                turn = (next + 2) & 3;
                seen[q] = walk;
            }
            const size_t length = forward(q, turn, nullptr);
            if (length > bestLength)
            {
                bestQuad = q;
                bestTurn = turn;
                bestLength = length;
            }
        }
        std::vector<uint32_t> strip;
        forward(bestQuad, bestTurn, &strip);
        if (strip.size() == 4) // one quad: the list (a, b, c, d)
            runs.quads.insert(runs.quads.end(), {strip[0], strip[1], strip[3], strip[2]});
        else
            runs.strips.push_back(std::move(strip));
    }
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
    // Shared by the model-wide keys and a texture's own; `where` names the texture.
    auto readTextureSize = [&](const json &v, const std::string &where) -> std::optional<int> {
        if (v.is_number_integer() && v.get<int>() >= 8 && v.get<int>() <= 1024)
            return v.get<int>();
        error(where + "'maxTextureSize': a whole number 8..1024");
        return std::nullopt;
    };
    auto readFormat = [&](const json &v, const std::string &where) -> std::optional<TexelFormat> {
        TexelFormat format;
        if (v.is_string() && texelFormatFromName(v.get<std::string>().c_str(), format))
            return format;
        error(where + "'format3d': A3I5, A5I3, Palette4, Palette16, Palette256, Compressed4x4 or Direct");
        return std::nullopt;
    };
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
            if (const std::optional<int> side = readTextureSize(v, ""))
                out.maxTextureSize = *side;
        }
        else if (key == "format3d")
            out.format3d = readFormat(v, "");
        else if (key == "textures")
        {
            out.textures.clear();
            if (!v.is_object())
                error("'textures': { \"IMAGE\": { \"format3d\": ..., \"maxTextureSize\": ... }, ... }");
            else
                for (const auto &[imageName, keys] : v.items())
                {
                    const std::string where = "'textures': '" + imageName + "': ";
                    if (!keys.is_object())
                    {
                        error(where + "an object { \"format3d\": ..., \"maxTextureSize\": ... }");
                        continue;
                    }
                    ModelImportSettings::TextureSetting &t = out.textures[imageName];
                    for (const auto &[textureKey, tv] : keys.items())
                        if (textureKey == "maxTextureSize")
                            t.maxTextureSize = readTextureSize(tv, where);
                        else if (textureKey == "format3d")
                            t.format3d = readFormat(tv, where);
                        else
                            error(where + "unknown key '" + textureKey + "' (format3d, maxTextureSize)");
                }
        }
        else if (key == "vertexColors")
        {
            if (!v.is_boolean())
                error("'vertexColors': true or false");
            else
                out.vertexColors = v.get<bool>();
        }
        else if (key == "quads")
        {
            if (!v.is_boolean())
                error("'quads': true or false");
            else
                out.quads = v.get<bool>();
        }
        else if (key == "animationFps")
        {
            if (!v.is_number_integer() || v.get<int>() < 1 || v.get<int>() > 60)
                error("'animationFps': a whole number 1..60");
            else
                out.animationFps = v.get<int>();
        }
        else if (key == "playOnce")
        {
            out.playOnce.clear();
            if (!v.is_array())
                error("'playOnce': a list of animation names");
            else
                for (const auto &n : v)
                    if (n.is_string())
                        out.playOnce.push_back(n.get<std::string>());
                    else
                        error("'playOnce': a list of animation names");
        }
        else if (key == "collisionBody")
        {
            const char *usage = "'collisionBody': { \"radius\", \"height\", \"move\", \"floorSnapLength\" } in metres";
            if (!v.is_object())
                error(usage);
            else
                for (const auto &[name, number] : v.items())
                {
                    double *field = name == "radius"            ? &out.collisionBody.radius
                                    : name == "height"          ? &out.collisionBody.height
                                    : name == "move"            ? &out.collisionBody.move
                                    : name == "floorSnapLength" ? &out.collisionBody.floorSnapLength
                                                                : nullptr;
                    if (!field || !number.is_number() || number.get<double>() < 0 || number.get<double>() > 100)
                        error(usage);
                    else
                        *field = number.get<double>();
                }
        }
        else if (key == "markers")
        {
            out.markers.clear();
            const char *shape = "'markers': { \"ANIMATION\": { \"MARKER\": SECONDS, ... }, ... }";
            if (!v.is_object())
                error(shape);
            else
                for (const auto &[animationName, list] : v.items())
                {
                    if (!list.is_object())
                    {
                        error(shape);
                        continue;
                    }
                    for (const auto &[markerName, seconds] : list.items())
                        if (!seconds.is_number() || seconds.get<double>() < 0)
                            error("'markers': '" + animationName + "' marker '" + markerName +
                                  "': seconds from the animation's start, 0 or more");
                        else
                            out.markers[animationName].push_back({markerName, seconds.get<double>()});
                }
        }
        else
            error("unknown key '" + key + "' (scale, upAxis, normals, exclude, maxTextureSize, format3d, textures, "
                  "vertexColors, quads, animationFps, playOnce, markers, collisionBody)");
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
    o << "// Generated by dlscene from the models folder (docs/learning/3d.html, section 5j). Do not edit; edit the "
         "models.\n\n";
    if (!textures.empty())
        o << artToCpp(textures) << "\n";
    o << "#include \"duality/core/math/geometry/collision_mesh.h\"\n"
         "#include \"duality/render/3d/animation_data.h\"\n#include \"duality/render/3d/mesh.h\"\n"
         "#include \"duality/render/3d/skeleton_data.h\"\n\n#include <cstdint>\n\nnamespace {\n";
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
              << ", " << raw(mesh.boundsMax[2] - mesh.boundsMin[2]) << "}}, " << mesh.boneCount << "};\n";
            o << "MeshEntry dlModelEntry" << id << "(dlModelMesh" << id << ");\n";
        }

    // Skeletons and animations (3D-14).
    auto quoted = [](const std::string &s) {
        std::string q = "\"";
        for (char c : s)
        {
            if (c == '"' || c == '\\')
                q += '\\';
            q += c;
        }
        return q + "\"";
    };
    auto poses = [&](const std::vector<BonePose> &list) {
        std::string text;
        for (size_t i = 0; i < list.size(); i++)
        {
            const BonePose &p = list[i];
            text += (i % 2 == 0 ? "\n    " : " ");
            text += "{{" + std::to_string(p.position[0]) + ", " + std::to_string(p.position[1]) + ", " +
                    std::to_string(p.position[2]) + "}, {" + std::to_string(p.rotation[0]) + ", " +
                    std::to_string(p.rotation[1]) + ", " + std::to_string(p.rotation[2]) + ", " +
                    std::to_string(p.rotation[3]) + "}},";
        }
        return text;
    };
    index = 0;
    for (const ConvertedModel &model : models)
        for (const ConvertedSkeleton &s : model.skeletons)
        {
            const std::string id = std::to_string(index++);
            const int bones = int(s.boneNames.size());
            o << "\n// skeleton \"" << s.name << "\": " << bones << " bones, scaleShift " << s.scaleShift << "\n";
            o << "const char *const dlSkeletonBoneNames" << id << "[] = {";
            for (int i = 0; i < bones; i++)
                o << (i % 6 == 0 ? "\n    " : " ") << quoted(s.boneNames[i]) << ",";
            o << "\n};\nconst int8_t dlSkeletonParents" << id << "[] = {";
            for (int i = 0; i < bones; i++)
                o << (i ? ", " : "") << s.parents[i];
            o << "};\nconst BonePose dlSkeletonRest" << id << "[] = {" << poses(s.rest) << "\n};\n";
            o << "const SkeletonData dlSkeleton" << id << "{" << quoted(s.name) << ", "
              << hex32(core::hashName(s.name.c_str())) << ", " << bones << ", dlSkeletonBoneNames" << id
              << ", dlSkeletonParents" << id << ", dlSkeletonRest" << id << ", " << s.scaleShift << "};\n";
            o << "SkeletonEntry dlSkeletonEntry" << id << "(dlSkeleton" << id << ");\n";
        }
    index = 0;
    for (const ConvertedModel &model : models)
        for (const ConvertedAnimation &a : model.animations)
        {
            const std::string id = std::to_string(index++);
            o << "\n// animation \"" << a.name << "\": " << a.frameCount << " samples at " << a.fps << " a second, "
              << (a.loop ? "looping" : "played once") << ", " << a.poses.size() * sizeof(BonePose) << " bytes\n";
            o << "const BonePose dlAnimationPoses" << id << "[] = {" << poses(a.poses) << "\n};\n";
            if (!a.markers.empty())
            {
                o << "const AnimationMarker dlAnimationMarkers" << id << "[] = {";
                for (const ConvertedAnimation::Marker &m : a.markers)
                    o << "\n    {" << quoted(m.name) << ", fx12::fromRaw(" << m.frameRaw << ")},";
                o << "\n};\n";
            }
            o << "const AnimationData dlAnimation" << id << "{" << quoted(a.name) << ", "
              << hex32(core::hashName(a.name.c_str())) << ", " << hex32(core::hashName(a.skeleton.c_str())) << ", "
              << a.boneCount << ", " << a.frameCount << ", " << a.fps << ", " << (a.loop ? "true" : "false")
              << ", dlAnimationPoses" << id;
            if (!a.markers.empty())
                o << ", dlAnimationMarkers" << id << ", " << a.markers.size();
            o << "};\n";
            o << "AnimationEntry dlAnimationEntry" << id << "(dlAnimation" << id << ");\n";
        }
    index = 0;
    for (const ConvertedModel &model : models)
        for (const ConvertedCollisionMesh &c : model.collisionMeshes)
            o << collisionMeshToCpp(c, std::to_string(index++));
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
    std::string line = text;
    if (r.bones > 0)
    {
        std::snprintf(text, sizeof text, "; %d bones, %d animation%s (%.1f KB)", r.bones, r.animations,
                      r.animations == 1 ? "" : "s", r.animationBytes / 1024.0);
        line += text;
    }
    for (const ConvertedCollisionMesh &c : model.collisionMeshes)
    {
        std::snprintf(text, sizeof text, "; collision \"%s\": %d triangles, %.1f m cells, %.1f KB", c.name.c_str(),
                      c.triangleCount(), (1 << c.cellShift) / 4096.0, c.bytes() / 1024.0);
        line += text;
    }
    if (!model.collisionMeshes.empty())
    {
        std::snprintf(text, sizeof text, "; at most %d near one body (the limit: %d)", r.collisionTrianglesNearABody,
                      DL_NEAR_PIECES);
        line += text;
    }
    return line;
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

std::vector<std::string> materialTextureNames(const std::string &artRoot, const std::vector<ConvertedModel> &models)
{
    std::vector<std::string> names;
    if (!artRoot.empty())
        for (const std::string &file : findArtFiles(artRoot))
            names.push_back(artName(artRoot, file));
    for (const Texture *t = Texture::first(); t; t = t->next())
        names.push_back(t->name());
    for (const ConvertedModel &m : models)
        names.insert(names.end(), m.textureNames.begin(), m.textureNames.end());
    return names;
}

AssetCosts modelCosts(const std::vector<ConvertedModel> &models)
{
    AssetCosts costs;
    for (const ConvertedModel &m : models)
    {
        for (const BakedArt &a : m.textures)
            if (a.texture3D) // its stored 3D form (textures_3d::upload)
            {
                const BakedTexture3D &t = *a.texture3D;
                costs.textures[a.name] = {t.format, t.width, t.height, std::max(1, t.frameCount),
                                          int(t.palette.size())};
            }
        for (const ConvertedMesh &mesh : m.meshes)
        {
            MeshCost &cost = costs.meshes[mesh.name];
            cost.polygons = mesh.polygons();
            cost.vertices = mesh.vertices();
            for (const ConvertedSurface &s : mesh.surfaces)
                cost.surfaceMaterials.push_back(s.material);
        }
    }
    return costs;
}

GeneratedCpp makeModelsCpp(const std::string &root, const std::string &artRoot, AssetCosts *costs)
{
    GeneratedCpp out;
    const std::vector<ConvertedModel> models = convertModelFolder(root, ModelParts::All, out.errors, out.warnings);
    std::set<std::string> artNames;
    if (!artRoot.empty())
        for (const std::string &file : findArtFiles(artRoot))
            artNames.insert(artName(artRoot, file));
    for (const ConvertedModel &m : models)
        for (const std::string &t : m.textureNames)
            if (artNames.count(t) || Texture::find(t.c_str()))
                out.errors.push_back(m.source + ": error: a texture named '" + t + "' exists already (in " +
                                     artRoot + "/ or the game's code)");
    if (!out.ok())
        return out;
    out.cpp = modelsToCpp(models);
    for (const ConvertedModel &m : models)
        out.report.push_back("  " + modelReportLine(m));
    if (costs)
        *costs = modelCosts(models);
    return out;
}

GeneratedCpp makeMaterialsCpp(const std::string &materialRoot, const std::string &artRoot,
                              const std::string &modelRoot)
{
    GeneratedCpp out;
    std::vector<std::string> modelErrors, modelWarnings; // the model run reports them
    const std::vector<ConvertedModel> models =
        modelRoot.empty() ? std::vector<ConvertedModel>{}
                          : convertModelFolder(modelRoot, ModelParts::Names, modelErrors, modelWarnings);
    const std::vector<std::string> textureNames = materialTextureNames(artRoot, models);
    std::vector<ConvertedMaterial> converted;
    for (const std::string &file : findMaterialFiles(materialRoot))
        if (ConvertedMaterial m; convertMaterialFile(materialRoot, file, textureNames, m, out.errors))
            converted.push_back(m);
    if (out.ok())
        out.cpp = materialsToCpp(mergeMaterials(converted, models));
    return out;
}
