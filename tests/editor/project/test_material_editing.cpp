// Tests for what the material inspector is made of: a key changed in a material file's text
// (material_text.h), the fields it shows (material_fields.h), and a registered material replaced while
// nodes point at it (RuntimeMaterials::replace).

#include "duality/asset_pipeline/models/material_converter.h"
#include "editor/project/game_folder/material_text.h"
#include "editor/project/node_types/material_fields.h"
#include "editor/widgets/property_fields/layer_bits.h"
#include "tests/check.h"

#include <algorithm>

namespace {

using Json = nlohmann::ordered_json;

std::string with(const std::string &text, const std::string &key, const Json &value)
{
    return withMaterialValue(text, key, value).value_or("(refused)");
}

} // namespace

TEST(material_text_changes_a_value_and_keeps_comments)
{
    const std::string text = "// Bands, outlined.\n{\n  \"albedoColor\": \"#60c0ff\", // sky\n  \"uv1Scale\": [4, 4],\n"
                             "  \"polygonId\": 8 // its own\n}\n";
    CHECK(with(text, "albedoColor", "#ff0000") ==
          "// Bands, outlined.\n{\n  \"albedoColor\": \"#ff0000\", // sky\n  \"uv1Scale\": [4, 4],\n"
          "  \"polygonId\": 8 // its own\n}\n");
    CHECK(with(text, "uv1Scale", Json::array({2, 0.5})).find("\"uv1Scale\": [2, 0.5],\n") != std::string::npos);
    CHECK(with(text, "polygonId", 9).find("\"polygonId\": 9 // its own\n}") != std::string::npos);
}

TEST(material_text_adds_a_key_after_the_last)
{
    CHECK(with("{\n  \"fog\": false\n}\n", "wireframe", true) == "{\n  \"fog\": false,\n  \"wireframe\": true\n}\n");
    CHECK(with("{\n  \"fog\": false // clear\n}\n", "wireframe", true) ==
          "{\n  \"fog\": false, // clear\n  \"wireframe\": true\n}\n");
    CHECK(with("{ \"fog\": false }", "wireframe", true) == "{ \"fog\": false, \"wireframe\": true }");
    CHECK(with("{}\n", "fog", false) == "{\n  \"fog\": false\n}\n");
    CHECK(with("{\n  // nothing yet\n}\n", "fog", false) == "{\n  // nothing yet\n  \"fog\": false\n}\n");
}

TEST(material_text_removes_a_key_with_its_comma)
{
    const std::string three = "{\n  \"fog\": false,\n  \"wireframe\": true,\n  \"polygonId\": 3\n}\n";
    CHECK(with(three, "fog", nullptr) == "{\n  \"wireframe\": true,\n  \"polygonId\": 3\n}\n");
    CHECK(with(three, "polygonId", nullptr) == "{\n  \"fog\": false,\n  \"wireframe\": true\n}\n");
    CHECK(with(three, "cullMode", nullptr) == three);
    CHECK(with("{ \"fog\": false, \"wireframe\": true }", "fog", nullptr) == "{ \"wireframe\": true }");
}

TEST(material_text_is_not_fooled_by_strings_and_nesting)
{
    const std::string text = "{\n  \"albedoTexture\": \"a // b, } \\\" c\", /* , \"fog\": 1 */\n  \"uv1Scale\": [1, 2]\n}\n";
    const std::string out = with(text, "fog", false);
    CHECK(out == "{\n  \"albedoTexture\": \"a // b, } \\\" c\", /* , \"fog\": 1 */\n  \"uv1Scale\": [1, 2],\n  \"fog\": false\n}\n");
    CHECK(with(out, "fog", nullptr) == text);
    CHECK(!withMaterialValue("[1]", "fog", false) && !withMaterialValue("{ \"fog\": ", "fog", false));
}

// Every edit of every field, in and out of every layout, still parses to what was asked.
TEST(material_text_edits_read_back)
{
    for (const std::string start : {"{}", "{\n}\n", "{ \"fog\": false }", "{\n  // c\n  \"fog\": false // d\n  // e\n}\n",
                                    "{\n  \"emission\": \"#102030\", \"fog\": false,\n\n  \"polygonId\": 2\n}"})
    {
        std::string text = start;
        for (const MaterialField &f : materialFields())
        {
            const Json value = f.member.defaultValue.is_null() ? Json("name") : f.member.defaultValue;
            text = with(text, f.member.name, value);
            CHECK(Json::parse(text, nullptr, false, true)[f.member.name] == value);
        }
        for (const MaterialField &f : materialFields())
        {
            text = with(text, f.member.name, nullptr);
            const Json left = Json::parse(text, nullptr, false, true);
            CHECK(left.is_object() && !left.contains(f.member.name));
        }
    }
}

TEST(material_fields_are_the_converters_keys_with_its_defaults)
{
    ConvertedMaterial plain;
    std::vector<std::string> errors;
    CHECK(parseMaterial("m", "{}", {}, plain, errors));
    for (const MaterialField &f : materialFields())
    {
        CHECK(!f.member.summary.empty() && !f.member.group.empty());
        ConvertedMaterial same;
        CHECK(parseMaterial("m", Json{{f.member.name, f.member.defaultValue}}.dump(), {}, same, errors));
        CHECK(materialsToCpp({same}) == materialsToCpp({plain}));
        for (const std::string &value : f.values)
            CHECK(parseMaterial("m", Json{{f.member.name, value}}.dump(), {}, same, errors));
    }
    CHECK(errors.empty());

    // The converter's message lists its keys: as many as there are fields, each one of them.
    ConvertedMaterial bad;
    CHECK(!parseMaterial("m", "{\"colour\": 1}", {}, bad, errors) && errors.size() == 1);
    const std::string keys = errors[0].substr(errors[0].find('('));
    CHECK(size_t(std::count(keys.begin(), keys.end(), ',')) + 1 == materialFields().size());
    for (const MaterialField &f : materialFields())
        CHECK(keys.find(f.member.name) != std::string::npos);
}

// A scene file's int is signed: a mask of every layer (-1) with one off was written as 4294967294.
TEST(layer_bits_stay_a_signed_number)
{
    CHECK(withLayerSwitched(-1, 0) == -2 && withLayerSwitched(-2, 0) == -1);
    CHECK(withLayerSwitched(0, 31) == INT32_MIN && withLayerSwitched(1, 1) == 3);
    CHECK(withLayerSwitched(int64_t(4294967295), 0) == -2); // a file with the old writing
}

TEST(runtime_materials_replace_keeps_the_address)
{
    RuntimeMaterials materials;
    ConvertedMaterial m;
    m.name = "test_replace/stone";
    materials.add(m);
    StandardMaterial3D *held = StandardMaterial3D::find("test_replace/stone");
    CHECK(held && held->fog);
    m.material.fog = false;
    m.albedoViewport = "Screen";
    CHECK(materials.replace(m));
    CHECK(StandardMaterial3D::find("test_replace/stone") == held && !held->fog);
    CHECK(std::string(held->albedoViewport) == "Screen" && materials.names().size() == 1);
    m.name = "test_replace/other";
    CHECK(!materials.replace(m) && !StandardMaterial3D::find("test_replace/other"));
}
