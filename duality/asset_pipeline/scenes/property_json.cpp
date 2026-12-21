#include "duality/asset_pipeline/scenes/property_json.h"
#include "duality/asset_pipeline/fonts/latin1_text.h"
#include "duality/asset_pipeline/project/color_text.h"
#include "duality/audio/audio.h"
#include "duality/core/math/geometry/collision_mesh.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/registry.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/standard_material_3d.h"
#include "duality/render/text/font.h"
#include "duality/render/textures/texture.h"

using json = nlohmann::json;

nlohmann::json propertyJson(const Property &p, const Node &node)
{
    switch (p.type)
    {
    case PropType::Int:
    {
        int32_t v;
        p.get(node, &v);
        return v;
    }
    case PropType::Bool:
    {
        bool v;
        p.get(node, &v);
        return v;
    }
    case PropType::Fx12:
    {
        fx12 v;
        p.get(node, &v);
        return v.raw() / 4096.0;
    }
    case PropType::Vector2:
    {
        Vector2 v;
        p.get(node, &v);
        return json::array({v.x.raw() / 4096.0, v.y.raw() / 4096.0});
    }
    case PropType::Angle:
    {
        int32_t v;
        p.get(node, &v);
        return v * 360.0 / 32768.0;
    }
    case PropType::Enum:
    {
        int32_t v;
        p.get(node, &v);
        const EnumValue *e = p.enumInfo->find(v);
        return e ? json(e->name) : json(v);
    }
    case PropType::Texture:
    {
        Texture *v;
        p.get(node, &v);
        return v ? json(v->name()) : json(nullptr);
    }
    case PropType::NodePath:
    {
        const char *v;
        p.get(node, &v);
        return v ? json(v) : json(nullptr);
    }
    case PropType::Scene:
    {
        const SceneData *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::String:
    {
        const char *v;
        p.get(node, &v);
        return v ? json(utf8FromLatin1(v)) : json(nullptr); // the engine's Latin-1 back to the file's UTF-8
    }
    case PropType::Color:
    {
        Color v;
        p.get(node, &v);
        return colorText(v);
    }
    case PropType::Font:
    {
        const Font *v;
        p.get(node, &v);
        return v ? json(v->name()) : json(nullptr);
    }
    case PropType::Sound:
    {
        const SoundEntry *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::TileMap:
    {
        const TileMapData *v;
        p.get(node, &v);
        return v ? json(v->name()) : json(nullptr);
    }
    case PropType::PointList:
    {
        PointList v;
        p.get(node, &v);
        json points = json::array();
        for (int i = 0; i < v.count; i++)
            points.push_back(json::array({v.points[i].x.raw() / 4096.0, v.points[i].y.raw() / 4096.0}));
        return points;
    }
    case PropType::Point3List:
    {
        Point3List v;
        p.get(node, &v);
        json points = json::array();
        for (int i = 0; i < v.count; i++)
            points.push_back(json::array(
                {v.points[i].x.raw() / 4096.0, v.points[i].y.raw() / 4096.0, v.points[i].z.raw() / 4096.0}));
        return points;
    }
    case PropType::Vector3:
    {
        Vector3 v;
        p.get(node, &v);
        return json::array({v.x.raw() / 4096.0, v.y.raw() / 4096.0, v.z.raw() / 4096.0});
    }
    case PropType::EulerAngles:
    {
        EulerAngles v;
        p.get(node, &v);
        return json::array({v.x * 360.0 / 32768.0, v.y * 360.0 / 32768.0, v.z * 360.0 / 32768.0});
    }
    case PropType::Mesh:
    {
        const Mesh *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::CollisionMesh:
    {
        const CollisionMesh *v;
        p.get(node, &v);
        return v ? json(v->name) : json(nullptr);
    }
    case PropType::Material:
    {
        StandardMaterial3D *v;
        p.get(node, &v);
        const char *name = StandardMaterial3D::nameOf(v);
        return name ? json(name) : json(nullptr);
    }
    }
    return nullptr;
}
