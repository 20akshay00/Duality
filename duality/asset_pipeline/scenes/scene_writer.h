// SceneWriter: builds a binary scene (scene_format.h). PC only.
//
// duality/asset_pipeline/ holds engine code that runs on the PC but never on the DS:
// the DS build skips this folder (duality.mk); the PC tests and the converter
// compile it. It may use the standard library freely (std::vector, std::string).
//
// The writer only encodes; it doesn't check values against the registry. The
// converter (step 1d-3) validates the JSON first, with proper messages, then
// calls this. The tests also use it to build scenes, including broken ones.
//
//     SceneWriter w;
//     int root = w.addNode("Node2D", "demo");
//     int sun  = w.addNode("Sprite2D", "sun", root);
//     w.setTexture(sun, "texture", "arrow");
//     w.setVec2(sun, "position", Vector2{128, 96});
//     std::vector<uint8_t> bytes = w.bytes();

#pragma once

#include "duality/core/color.h"
#include "duality/core/math/linalg/euler_angles.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/nodes/io/scene_data.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

class SceneWriter
{
public:
    // Returns the node's index, which children pass as their parent.
    // The first node is the root (parent -1); every other parent must exist already.
    int addNode(const char *type, const char *name, int parent = -1);

    void setInt(int node, const char *property, int32_t value);
    void setBool(int node, const char *property, bool value);
    void setFx12(int node, const char *property, fx12 value);
    void setVec2(int node, const char *property, Vector2 value);
    void setAngle(int node, const char *property, int32_t binaryAngle); // 32768 = one turn
    void setEnum(int node, const char *property, int32_t value);
    void setTexture(int node, const char *property, const char *textureName);
    void setNodePath(int node, const char *property, const char *path);
    void setScene(int node, const char *property, const char *sceneName);
    void setString(int node, const char *property, const char *text);
    void setColor(int node, const char *property, Color color);
    void setFont(int node, const char *property, const char *fontName);
    void setSound(int node, const char *property, const char *soundName);
    void setTileMap(int node, const char *property, const char *mapName);
    void setPoints(int node, const char *property, const std::vector<Vector2> &points); // at most MAX_PROPERTY_POINTS
    void setPoints3(int node, const char *property, const std::vector<Vector3> &points); // at most MAX_PROPERTY_POINTS_3D
    void setVec3(int node, const char *property, Vector3 value);
    void setEuler(int node, const char *property, EulerAngles binaryAngles); // each wrapped to one turn
    void setMesh(int node, const char *property, const char *meshName);

    // A connection: node `from`'s signal to node `to`'s method (by index).
    void connect(int from, const char *signal, int to, const char *method);
    // Node `node` is in the group `group` (Node::addToGroup).
    void addToGroup(int node, const char *group);

    // The scene's settings (its file's "layout" and "screen"; scene_data.h). Default: Dual.
    void setSettings(SceneSettings settings) { settings_ = settings; }

    // Any bytes under any property ID: for testing what the loader rejects.
    void setRaw(int node, uint32_t propertyId, std::vector<uint8_t> value);

    std::vector<uint8_t> bytes() const;
    int nodeCount() const { return int(nodes_.size()); }

private:
    SceneSettings settings_;
    struct PropertyValue
    {
        uint32_t id;
        std::vector<uint8_t> value;
    };
    struct NodeRecord
    {
        uint32_t type;
        int parent;
        uint32_t nameOffset;
        std::vector<PropertyValue> props;
    };

    struct ConnectionRecord
    {
        int from;
        uint32_t signal;
        int to;
        uint32_t method;
    };
    std::vector<ConnectionRecord> connections_;
    std::vector<std::pair<int, uint32_t>> groups_; // node index, group ID

    uint32_t addString(const char *text);
    void add(int node, const char *property, std::vector<uint8_t> value);

    std::vector<NodeRecord> nodes_;
    std::string strings_; // NUL-separated
};
