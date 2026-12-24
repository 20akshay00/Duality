#include "duality/asset_pipeline/scenes/configuration_warnings.h"

#include <algorithm>

namespace {

using Json = nlohmann::ordered_json;

// A property set to something (not unset, null or "").
bool isSet(const Json &props, const char *key)
{
    if (!props.is_object() || !props.contains(key))
        return false;
    const Json &v = props[key];
    return !v.is_null() && !(v.is_string() && v.get<std::string>().empty());
}

std::string text(const Json &props, const char *key, const char *otherwise)
{
    return props.is_object() && props.contains(key) && props[key].is_string() ? props[key].get<std::string>() : otherwise;
}

} // namespace

std::vector<std::string> configurationWarnings(const WarningNode &n, const IsA &isA)
{
    std::vector<std::string> out;
    if (n.type.empty())
        return out;
    const Json &p = n.props;

    if ((isA(n.type, "Sprite2D") || isA(n.type, "Background2D")) && !isSet(p, "texture"))
        out.push_back("Has no texture: it draws nothing.");
    if (isA(n.type, "TileMapLayer") && !isSet(p, "map"))
        out.push_back("Has no map: it draws nothing and collides with nothing.");
    if ((isA(n.type, "AudioStreamPlayer") || isA(n.type, "AudioStreamPlayer2D") || isA(n.type, "AudioStreamPlayer3D")) &&
        !isSet(p, "stream"))
        out.push_back("Has no stream: it plays nothing.");
    if (isA(n.type, "Keyboard") && !isSet(p, "label"))
        out.push_back("Has no label: the player can't see what they type.");
    if (isA(n.type, "Button") && n.childrenKnown &&
        std::none_of(n.childTypes.begin(), n.childTypes.end(), [&](const std::string &c) { return isA(c, "Label"); }))
        out.push_back("Has no Label child: it shows no text.");
    if (isA(n.type, "SubViewport") && n.childrenKnown &&
        std::none_of(n.childTypes.begin(), n.childTypes.end(), [&](const std::string &c) { return isA(c, "Camera3D"); }))
        out.push_back("Has no Camera3D child: it draws no picture.");
    if (isA(n.type, "Slider") && n.childrenKnown &&
        std::find(n.childNames.begin(), n.childNames.end(), "Grabber") == n.childNames.end())
        out.push_back("Has no child named Grabber: nothing shows the value.");
    if (isA(n.type, "ScrollContainer") && n.childrenKnown &&
        std::none_of(n.childTypes.begin(), n.childTypes.end(), [&](const std::string &c) { return isA(c, "Control"); }))
        out.push_back("Has no child control to scroll: give it a VBoxContainer or GridContainer holding the items.");
    if (isA(n.type, "ScrollContainer") && !isSet(p, "size"))
        out.push_back("Has no size: every item is outside its box, so none is drawn.");
    if ((isA(n.type, "CollisionObject2D") || isA(n.type, "ShapeCast2D")) && text(p, "shape", "Circle") == "Polygon")
    {
        const size_t points = p.contains("polygon") && p["polygon"].is_array() ? p["polygon"].size() : 0;
        if (points < 3)
            out.push_back("Its polygon has " + std::to_string(points) + " points: it collides with nothing.");
    }
    if ((isA(n.type, "RayCast2D") || isA(n.type, "ShapeCast2D")) && p.contains("targetPosition") && p["targetPosition"].is_array() &&
        p["targetPosition"].size() == 2 && p["targetPosition"][0] == 0 && p["targetPosition"][1] == 0)
        out.push_back("Its target is (0, 0): it hits nothing.");
    if (isA(n.type, "ShapeCast2D") && text(p, "shape", "Circle") == "WorldBoundary")
        out.push_back("Its shape is a world boundary, which can't move: it hits nothing.");
    if (isA(n.type, "BoneAttachment3D"))
    {
        if (!n.parentType.empty() && !isA(n.parentType, "Skeleton3D"))
            out.push_back("Isn't a child of a Skeleton3D: it follows no bone.");
        else if (!isSet(p, "boneName"))
            out.push_back("Has no bone name: it follows no bone.");
    }
    // (A keyframe library needs no skeleton; whether `library` names one is the scene run's check.)
    if (isA(n.type, "AnimationPlayer") && !isSet(p, "library"))
        out.push_back("Has no library: it plays nothing.");
    return out;
}
