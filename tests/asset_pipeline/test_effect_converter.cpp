// The particle effect converter (3D-21): effect files into layers, its checks' messages, and the
// generated effects.cpp.

#include "duality/asset_pipeline/models/effect_converter.h"
#include "tests/check.h"

#include <string>
#include <vector>

namespace {

bool hasError(const std::vector<std::string> &errors, const std::string &part)
{
    for (const std::string &e : errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

bool parse(const std::string &text, ConvertedEffect &out, std::vector<std::string> &errors)
{
    return parseEffect("effects/fire.effect.json", text, {"sparks"}, out, errors);
}

} // namespace

TEST(effect_converter_reads_a_layer)
{
    ConvertedEffect e;
    std::vector<std::string> errors;
    CHECK(parse(R"({ "texture": "sparks", "layers": [
        { "name": "embers", "rate": 40, "shape": "Sphere", "radius": 0.25, "spread": 90, "speed": 2,
          "lifetime": 1.5, "lifetimeSpread": 0.5, "gravity": [0, -2, 0], "drag": 0.5,
          "size": [[0, 0.5], [1, 0]], "colour": [[0, "#ffffff"], [1, "#ff0000"]], "alpha": 0.5,
          "frameCount": 4, "frameRate": 8, "blend": "Cutout", "align": "Velocity", "polygonIds": [50, 50] } ] })",
                e, errors));
    CHECK(errors.empty());
    CHECK(e.texture == "sparks");
    CHECK(e.layerNames.size() == 1 && e.layerNames[0] == "embers");
    const ParticleLayerData &d = e.layers[0];
    CHECK(d.rate == fx12(40));
    CHECK(d.shape == ParticleShape::Sphere && d.radius == fx12(1) / 4);
    CHECK(d.spread == 8192);
    CHECK(d.lifetime == fx12(1.5) && d.lifetimeSpread == fx12(1) / 2);
    CHECK(d.gravity.y == fx12(-2));
    CHECK(d.size.count == 2 && d.size.valueAt(0) == 2048 && d.size.valueAt(65535) == 0);
    CHECK(d.size.valueAt(32768) == 1024);
    CHECK(d.colour.colourAt(0) == 0x7FFF && d.colour.colourAt(65535) == 31);
    CHECK(d.alpha.valueAt(1000) == 16);
    CHECK(d.frameCount == 4 && d.frameRate == fx12(8));
    CHECK(d.blend == ParticleBlend::Cutout && d.align == ParticleAlign::Velocity);
    CHECK(d.idFirst == 50 && d.idLast == 50);
}

TEST(effect_converter_says_what_to_fix)
{
    ConvertedEffect e;
    std::vector<std::string> errors;
    CHECK(!parse(R"({ "texture": "nothing", "layers": [
        { "name": "a" },
        { "name": "b", "rate": 5, "shape": "Cube", "lifetime": 1, "lifetimeSpread": 2 },
        { "name": "b", "burst": 3, "alpha": [[0.5, 1], [0.2, 0]], "polygonIds": [10, 5], "colur": "#fff" } ] })",
                 e, errors));
    CHECK(hasError(errors, "no art named \"nothing\""));
    CHECK(hasError(errors, "a: it emits nothing"));
    CHECK(hasError(errors, "b: 'shape': one of Point, Sphere, Ring, Line"));
    CHECK(hasError(errors, "'lifetimeSpread' must be less than 'lifetime'"));
    CHECK(hasError(errors, "two layers have this name"));
    CHECK(hasError(errors, "keys in increasing age"));
    CHECK(hasError(errors, "'polygonIds': [first, last]"));
    CHECK(hasError(errors, "unknown key 'colur'"));

    errors.clear();
    CHECK(!parse(R"({ "layers": [] })", e, errors));
    CHECK(hasError(errors, "'layers': a list of at least one layer"));
}

TEST(effect_converter_writes_cpp)
{
    ConvertedEffect e;
    std::vector<std::string> errors;
    CHECK(parse(R"({ "layers": [ { "name": "ring", "burst": 24, "shape": "Ring", "radius": 1 } ] })", e, errors));
    e.name = "frost/nova";
    const std::string cpp = effectsToCpp({e});
    CHECK(cpp.find("const ParticleLayerData effect_frost_nova_layers[] = {") != std::string::npos);
    CHECK(cpp.find(".name = \"ring\"") != std::string::npos);
    CHECK(cpp.find(".burst = 24, .shape = ParticleShape::Ring") != std::string::npos);
    CHECK(cpp.find("ParticleEffect effect_frost_nova(\"frost/nova\", effect_frost_nova_layers, 1, \"\");") !=
          std::string::npos);
}
