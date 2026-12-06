#include "editor/canvas/view_3d/collision_shape_lines.h"

#include "duality/nodes/3d/physics/collision_object3d.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>

namespace {

constexpr uint32_t SHAPE_RGB = 0x40e070; // gizmo_style::SHAPE
constexpr float FAINT = 0.45f, BEHIND = 0.25f;
constexpr int CIRCLE_PIECES = 32;
constexpr float PI = 3.14159265f;

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
Vec3f toVec(Vector3 v) { return {toFloat(v.x), toFloat(v.y), toFloat(v.z)}; }
float length(Vec3f v) { return std::sqrt(dot(v, v)); }
Vec3f unit(Vec3f v)
{
    const float l = length(v);
    return l > 0 ? v * (1 / l) : Vec3f{};
}

struct LineSink
{
    const OrbitCamera &camera;
    float width, height;
    std::vector<ViewLine> &out;
    float alpha = FAINT;

    void add(Vec3f a, Vec3f b) const
    {
        ViewLine l;
        if (!camera.projectLine(a, b, width, height, l.x0, l.y0, l.x1, l.y1, &l.depth0, &l.depth1))
            return;
        l.rgb = SHAPE_RGB;
        l.alpha0 = l.alpha1 = alpha;
        l.behindAlpha = BEHIND;
        l.onSurfaces = true;
        out.push_back(l);
    }
    // An arc round `centre` from angle `from` to `to` (radians), u at 0 and v at a quarter turn.
    void arc(Vec3f centre, Vec3f u, Vec3f v, float from, float to) const
    {
        const int pieces = std::max(2, int(std::lround(float(CIRCLE_PIECES) * (to - from) / (2 * PI))));
        auto at = [&](int k) {
            const float t = from + (to - from) * float(k) / float(pieces);
            return centre + u * std::cos(t) + v * std::sin(t);
        };
        for (int k = 0; k < pieces; k++)
            add(at(k), at(k + 1));
    }
};

void addShape(const CollisionObject3D &object, const LineSink &sink)
{
    const Transform3D &t = object.globalTransform();
    const Vec3f o = toVec(t.origin), bx = toVec(t.basis.x), by = toVec(t.basis.y), bz = toVec(t.basis.z);
    const float r = toFloat(object.radius);
    switch (object.shape)
    {
    case CollisionShape3D::Sphere:
    {
        const float radius = r * std::max({length(bx), length(by), length(bz)});
        const Vec3f x = unit(bx) * radius, y = unit(by) * radius, z = unit(bz) * radius;
        sink.arc(o, x, y, 0, 2 * PI);
        sink.arc(o, y, z, 0, 2 * PI);
        sink.arc(o, z, x, 0, 2 * PI);
        break;
    }
    case CollisionShape3D::Box:
    {
        const Vec3f hx = bx * toFloat(object.halfSize.x), hy = by * toFloat(object.halfSize.y),
                    hz = bz * toFloat(object.halfSize.z);
        auto corner = [&](int k) { return o + hx * (k & 1 ? 1.f : -1.f) + hy * (k & 2 ? 1.f : -1.f) + hz * (k & 4 ? 1.f : -1.f); };
        for (int k = 0; k < 8; k++)
            for (int bit = 1; bit < 8; bit <<= 1)
                if (!(k & bit))
                    sink.add(corner(k), corner(k | bit));
        break;
    }
    case CollisionShape3D::Capsule:
    {
        const float radius = r * std::max(length(bx), length(bz));
        const Vec3f up = unit(by), x = unit(bx) * radius, z = unit(bz) * radius;
        const float reach = std::max(0.0f, toFloat(object.height) / 2 * length(by) - radius);
        const Vec3f top = o + up * reach, bottom = o - up * reach, cap = up * radius;
        for (const Vec3f end : {top, bottom})
            sink.arc(end, x, z, 0, 2 * PI);
        for (const Vec3f side : {x, z, x * -1, z * -1})
            sink.add(bottom + side, top + side);
        sink.arc(top, x, cap, 0, PI);
        sink.arc(top, z, cap, 0, PI);
        sink.arc(bottom, x, cap * -1, 0, PI);
        sink.arc(bottom, z, cap * -1, 0, PI);
        break;
    }
    case CollisionShape3D::WorldBoundary:
    {
        // The plane across the node's y: its x and z directions, 2 m each way.
        const Vec3f up = unit(by), x = unit(bx), z = unit(bz);
        for (int i = -2; i <= 2; i++)
        {
            sink.add(o + x * float(i) - z * 2.f, o + x * float(i) + z * 2.f);
            sink.add(o + z * float(i) - x * 2.f, o + z * float(i) + x * 2.f);
        }
        sink.add(o, o + up);
        sink.add(o + up, o + up * 0.8f + x * 0.12f);
        sink.add(o + up, o + up * 0.8f - x * 0.12f);
        break;
    }
    case CollisionShape3D::Mesh:
    {
        const CollisionMesh *mesh = object.collisionMesh;
        if (!mesh || !mesh->triangles)
            break;
        std::set<uint32_t> drawn; // edges shared by two triangles are drawn once
        auto vertex = [&](int i) {
            const Vec3f p = toVec(mesh->vertices[i]);
            return o + bx * p.x + by * p.y + bz * p.z;
        };
        for (int tri = 0; tri < mesh->triangleCount; tri++)
            for (int e = 0; e < 3; e++)
            {
                const uint32_t a = mesh->triangles[tri][e], b = mesh->triangles[tri][(e + 1) % 3];
                if (drawn.insert(std::min(a, b) << 16 | std::max(a, b)).second)
                    sink.add(vertex(int(a)), vertex(int(b)));
            }
        break;
    }
    }
}

void addUnder(const Node &node, const Node *selected, LineSink &sink)
{
    if (const Node3D *n3 = node.as<Node3D>(); n3 && !n3->isVisibleInTree())
        return;
    if (const CollisionObject3D *object = node.as<CollisionObject3D>())
    {
        sink.alpha = &node == selected ? 1.0f : FAINT;
        addShape(*object, sink);
    }
    for (const Node &child : node.children())
        addUnder(child, selected, sink);
}

} // namespace

std::vector<ViewLine> collisionShapeLines(const Node &root, const Node *selected, const OrbitCamera &camera,
                                          float width, float height)
{
    std::vector<ViewLine> out;
    LineSink sink{camera, width, height, out};
    addUnder(root, selected, sink);
    return out;
}
