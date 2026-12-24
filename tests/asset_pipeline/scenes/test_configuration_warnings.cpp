// Tests for configuration warnings (duality/asset_pipeline/scenes/configuration_warnings.h): each rule,
// and a node set up right has none.

#include "duality/asset_pipeline/scenes/configuration_warnings.h"
#include "tests/check.h"

namespace {

// A small hierarchy: AnimatedSprite2D -> Sprite2D, Area2D -> CollisionObject2D, Button.
bool isA(const std::string &type, const std::string &base)
{
    if (type == base)
        return true;
    if (type == "AnimatedSprite2D")
        return base == "Sprite2D";
    if (type == "Area2D")
        return base == "CollisionObject2D";
    return false;
}

std::vector<std::string> warnings(const std::string &type, const char *props, std::vector<std::string> children = {},
                                  bool childrenKnown = true)
{
    return configurationWarnings({type, nlohmann::ordered_json::parse(props), std::move(children), childrenKnown}, isA);
}

} // namespace

TEST(configuration_warnings_find_missing_resources)
{
    CHECK(warnings("Sprite2D", "{}").size() == 1);
    CHECK(warnings("AnimatedSprite2D", R"({ "texture": "" })").size() == 1); // through the base
    CHECK(warnings("Sprite2D", R"({ "texture": "robot" })").empty());
    CHECK(warnings("TileMapLayer", "{}").size() == 1);
    CHECK(warnings("AudioStreamPlayer", R"({ "stream": "music/theme" })").empty());
    CHECK(warnings("AudioStreamPlayer2D", "{}").size() == 1);
    CHECK(warnings("AudioStreamPlayer3D", R"({ "stream": "door" })").empty());
    CHECK(warnings("Keyboard", "{}")[0].find("label") != std::string::npos);
}

TEST(configuration_warnings_check_children_and_shapes)
{
    CHECK(warnings("Button", "{}", {"Sprite2D"}).size() == 1);
    CHECK(warnings("Button", "{}", {"Label", "Sprite2D"}).empty());
    CHECK(warnings("SubViewport", "{}", {"Node3D"}).size() == 1);
    CHECK(warnings("SubViewport", "{}", {"Camera3D"}).empty());
    CHECK(warnings("Button", "{}", {}, false).empty()); // an instance: its children are elsewhere
    // A slider shows its value by a child named Grabber.
    const auto slider = [](std::vector<std::string> names) {
        return configurationWarnings({"HSlider", nlohmann::ordered_json::object(), {}, true, std::move(names)},
                                     [](const std::string &t, const std::string &b) { return t == b || b == "Slider"; });
    };
    CHECK(slider({"Track"}).size() == 1 && slider({"Track", "Grabber"}).empty());
    // A scroll container needs a box and a child control holding the items.
    CHECK(warnings("ScrollContainer", R"({ "size": [100, 60] })", {"Control"}).empty());
    CHECK(warnings("ScrollContainer", R"({ "size": [100, 60] })", {"Node2D"}).size() == 1);
    CHECK(warnings("ScrollContainer", "{}", {"Control"}).size() == 1);
    CHECK(warnings("Area2D", R"({ "shape": "Polygon", "polygon": [[0, 0], [8, 0]] })").size() == 1);
    CHECK(warnings("Area2D", R"({ "shape": "Polygon", "polygon": [[0, 0], [8, 0], [8, 8]] })").empty());
    CHECK(warnings("Area2D", "{}").empty()); // a circle by default
    CHECK(warnings("RayCast2D", R"({ "targetPosition": [0, 0] })").size() == 1);
    CHECK(warnings("RayCast2D", "{}").empty());
    CHECK(warnings("ShapeCast2D", "{}").empty());
    CHECK(warnings("ShapeCast2D", R"({ "targetPosition": [0, 0] })").size() == 1);
    CHECK(warnings("ShapeCast2D", R"({ "shape": "WorldBoundary" })").size() == 1);
    CHECK(warnings("ShapeCast2D", R"({ "shape": "Polygon" })").size() == 1);
}

TEST(configuration_warnings_check_skeletal_animation_nodes)
{
    const auto attachment = [](const char *parent, const char *props) {
        return configurationWarnings({"BoneAttachment3D", nlohmann::ordered_json::parse(props), {}, true, {}, parent},
                                     isA);
    };
    CHECK(attachment("Node3D", R"({ "boneName": "Hand" })").size() == 1);
    CHECK(attachment("Skeleton3D", "{}").size() == 1);
    CHECK(attachment("Skeleton3D", R"({ "boneName": "Hand" })").empty());
    CHECK(warnings("AnimationPlayer", R"({ "skeleton": "../Skeleton3D" })").size() == 1);
    CHECK(warnings("AnimationPlayer", R"({ "library": "intro" })").empty()); // keyframes need no skeleton
    CHECK(warnings("AnimationPlayer", R"({ "library": "walker", "skeleton": "../Skeleton3D" })").empty());
}
