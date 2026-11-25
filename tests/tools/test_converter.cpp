// Tests for the scene converter (duality/tools/scene_converter): JSON in,
// checked against the registry, binary out; and the registry export.

#include "duality/render/texture.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/tools/scene_converter.h"
#include "tests/check.h"

#include <cstring>
#include <string>

namespace {

void noPixels(Canvas &) {}
Texture convArrow = Texture::procedural("conv_arrow", 32, 32, noPixels);

class Cannon : public Node2D
{
    DL_NODE(Cannon, Node2D)

public:
    fx12 power = 1;
    NodeRef<Sprite2D> muzzle;
};

bool hasError(const ConvertResult &r, const char *part)
{
    for (const std::string &e : r.errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

const char *DEMO = R"({
  // Comments are allowed.
  "nodes": [
    { "name": "cannon", "type": "Cannon", "props": { "power": 2.5, "muzzle": "barrel/tip" } },
    { "name": "barrel", "type": "Node2D", "parent": ".", "props": { "rotation": 90 } },
    { "name": "tip", "type": "Sprite2D", "parent": "barrel",
      "props": { "texture": "conv_arrow", "position": [12.5, -3], "screens": "Both", "zIndex": 2,
                 "visible": false } }
  ]
})";

} // namespace

DL_TYPE(Cannon, DL_FIELD(power), DL_FIELD(muzzle));

TEST(converter_round_trip_json_to_loaded_tree)
{
    ConvertResult r = convertScene(DEMO);
    for (const std::string &e : r.errors)
        test::fail(__FILE__, __LINE__, "unexpected: " + e);
    CHECK(r.ok() && !r.bytes.empty());

    SceneData data{"demo", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);

    Cannon *cannon = tree.root()->as<Cannon>();
    CHECK(cannon && std::strcmp(cannon->name(), "cannon") == 0);
    CHECK(cannon->power == 2.5_fx);
    Sprite2D *tip = cannon->getNode<Sprite2D>("barrel/tip");
    CHECK(cannon->muzzle.get() == tip);
    CHECK(cannon->getNode<Node2D>("barrel")->rotation == 8192); // 90 degrees = a quarter of 32768
    CHECK(tip->texture() == &convArrow);
    CHECK(tip->position == (Vector2{12.5_fx, -3}));
    CHECK(tip->screens() == Screens::Both);
    CHECK(tip->zIndex == 2);
    CHECK(!tip->visible);
}

TEST(converter_reports_mistakes_with_suggestions)
{
    ConvertResult r = convertScene(R"({ "nodes": [
        { "name": "root", "type": "Node2D" },
        { "name": "a", "type": "Sprite2d", "parent": "." },
        { "name": "b", "type": "Sprite2D", "parent": ".",
          "props": { "scal": [1, 1], "texture": "conv_arow", "screens": "Botom", "zIndex": 1.5 } },
        { "name": "c", "type": "Node2D", "parent": "nope" },
        { "name": "b", "type": "Node2D", "parent": "." },
        { "name": "d", "type": "Cannon", "parent": ".", "props": { "muzzle": "../b/x", "power": "lots" } },
        { "name": "e", "type": "Node2D", "parent": ".", "colour": 3 }
    ] })");
    CHECK(!r.ok());
    CHECK(r.bytes.empty());
    CHECK(hasError(r, "a: unknown type 'Sprite2d' (did you mean 'Sprite2D'?)"));
    CHECK(hasError(r, "b: Sprite2D has no property 'scal' (did you mean 'scale'?)"));
    CHECK(hasError(r, "b.texture: unknown texture \"conv_arow\" (did you mean 'conv_arrow'?)"));
    CHECK(hasError(r, "b.screens: \"Botom\" is not a Screens (did you mean 'Bottom'?)"));
    CHECK(hasError(r, "b.zIndex: expected a whole number, got 1.5"));
    CHECK(hasError(r, "c: parent 'nope' doesn't exist"));
    CHECK(hasError(r, "b: two nodes have this path"));
    CHECK(hasError(r, "d.power: expected a number"));
    CHECK(hasError(r, "d.muzzle: path '../b/x' doesn't lead to a node (it would be 'b/x' from the root)"));
    CHECK(hasError(r, "unknown key 'colour'"));
}

TEST(converter_rejects_bad_files)
{
    CHECK(hasError(convertScene("{ \"nodes\": [ { \"name\": \"r\" \"type\": \"Node\" } ] }"), "JSON parse error at line 1"));
    CHECK(hasError(convertScene("{ \"things\": [] }"), "expected { \"nodes\""));
    CHECK(hasError(convertScene(R"({ "nodes": [ { "name": "r", "type": "Node", "parent": "." } ] })"),
                   "the first node is the root"));
    // A child of a broken node is skipped, not reported again.
    ConvertResult r = convertScene(R"({ "nodes": [
        { "name": "r", "type": "Node" },
        { "name": "x", "type": "Nope", "parent": "." },
        { "name": "y", "type": "Node", "parent": "x" } ] })");
    CHECK(r.errors.size() == 1);
}

TEST(registry_export_lists_types_defaults_enums_textures)
{
    std::string j = registryJson();
    CHECK(j.find("\"name\": \"Sprite2D\"") != std::string::npos);
    CHECK(j.find("\"base\": \"Node2D\"") != std::string::npos);
    CHECK(j.find("\"name\": \"Cannon\"") != std::string::npos);
    CHECK(j.find("\"type\": \"NodePath\"") != std::string::npos);
    CHECK(j.find("\"enum\": \"Screens\"") != std::string::npos);
    CHECK(j.find("\"default\": \"Top\"") != std::string::npos); // Sprite2D's screens
    CHECK(j.find("\"name\": \"conv_arrow\"") != std::string::npos);
}
