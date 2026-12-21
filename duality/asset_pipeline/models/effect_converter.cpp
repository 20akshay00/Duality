#include "duality/asset_pipeline/models/effect_converter.h"

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/project/color_text.h"
#include "duality/asset_pipeline/project/text_file.h"
#include "duality/render/textures/texture.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <functional>
#include <set>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

constexpr const char *EXTENSION = ".effect.json";

constexpr const char *SHAPE_NAMES[] = {"Point", "Sphere", "Ring", "Line"};
constexpr const char *BLEND_NAMES[] = {"Cutout", "Translucent"};
constexpr const char *ALIGN_NAMES[] = {"Camera", "Velocity", "Ground"};

constexpr const char *LAYER_KEYS[] = {
    "name",      "rate",     "burst",      "shape",      "radius",           "surfaceOnly", "lineEnd",
    "direction", "spread",   "speed",      "speedSpread", "radialSpeed",     "lifetime",    "lifetimeSpread",
    "gravity",   "drag",     "size",       "colour",     "alpha",            "firstFrame",  "frameCount",
    "frameRate", "randomFirstFrame", "blend", "align",    "stretch",         "polygonIds"};

std::string slashes(std::string s)
{
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

bool endsWith(const std::string &s, const std::string &end)
{
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

template <size_t N>
std::string joined(const char *const (&names)[N])
{
    std::string s;
    for (size_t i = 0; i < N; i++)
        s += (i ? ", " : "") + std::string(names[i]);
    return s;
}

std::string fxCpp(fx12 v) { return "fx12::fromRaw(" + std::to_string(v.raw()) + ")"; }
std::string vectorCpp(Vector3 v) { return "Vector3{" + fxCpp(v.x) + ", " + fxCpp(v.y) + ", " + fxCpp(v.z) + "}"; }

std::string curveCpp(const ParticleCurve &c)
{
    std::string s = "ParticleCurve::fromKeys({";
    for (int i = 0; i < c.count; i++)
        s += (i ? ", " : "") + std::string("{") + std::to_string(c.age[i]) + ", " + std::to_string(c.value[i]) + "}";
    return s + "})";
}

std::string identifierFor(const std::string &name)
{
    std::string id = "effect_";
    for (char c : name)
        id += std::isalnum(uint8_t(c)) ? c : '_';
    return id;
}

// One layer's keys; problems through `error` (which names the layer).
struct LayerReader
{
    const json &v;
    const std::string &key;
    const std::function<void(const std::string &)> &error;

    bool number(double lo, double hi, double &out, const char *what) const
    {
        if (!v.is_number() || v.get<double>() < lo || v.get<double>() > hi)
        {
            error("'" + key + "': " + what);
            return false;
        }
        out = v.get<double>();
        return true;
    }
    void fx(double lo, double hi, fx12 &out, const char *what) const
    {
        double d;
        if (number(lo, hi, d, what))
            out = fx12::fromRaw(int32_t(std::lround(d * 4096.0)));
    }
    template <class I>
    void integer(int lo, int hi, I &out, const char *what) const
    {
        if (!v.is_number_integer() || v.get<int>() < lo || v.get<int>() > hi)
            return error("'" + key + "': " + what);
        out = I(v.get<int>());
    }
    void flag(bool &out) const
    {
        if (!v.is_boolean())
            return error("'" + key + "': true or false");
        out = v.get<bool>();
    }
    void vector(double limit, Vector3 &out) const
    {
        if (!v.is_array() || v.size() != 3 || !v[0].is_number() || !v[1].is_number() || !v[2].is_number())
            return error("'" + key + "': three numbers, [x, y, z]");
        for (int i = 0; i < 3; i++)
            if (std::fabs(v[i].get<double>()) > limit)
                return error("'" + key + "': each number within -" + std::to_string(int(limit)) + " .. " +
                             std::to_string(int(limit)));
        out = {fx12::fromRaw(int32_t(std::lround(v[0].get<double>() * 4096))),
               fx12::fromRaw(int32_t(std::lround(v[1].get<double>() * 4096))),
               fx12::fromRaw(int32_t(std::lround(v[2].get<double>() * 4096)))};
    }
    template <class E, size_t N>
    void choice(const char *const (&names)[N], E &out) const
    {
        if (v.is_string())
            for (size_t i = 0; i < N; i++)
                if (v.get<std::string>() == names[i])
                {
                    out = E(i);
                    return;
                }
        error("'" + key + "': one of " + joined(names));
    }

    // A curve: one value, or up to 4 keys [age 0..1, value] in increasing age. `value` reads one value
    // into an int32 (false: it reported why).
    void curve(ParticleCurve &out, const std::function<bool(const json &, int32_t &)> &value,
               const char *what) const
    {
        int32_t single;
        if (!v.is_array() || (v.size() > 0 && !v[0].is_array()))
        {
            if (value(v, single))
                out = ParticleCurve::constant(single);
            return;
        }
        if (v.empty() || v.size() > ParticleCurve::MAX_KEYS)
            return error("'" + key + "': 1 to 4 keys, [[age, " + what + "], ...] with ages 0 .. 1");
        ParticleCurve c;
        for (const json &k : v)
        {
            if (!k.is_array() || k.size() != 2 || !k[0].is_number() || k[0].get<double>() < 0 || k[0].get<double>() > 1)
                return error("'" + key + "': each key is [age, " + what + "], the age 0 .. 1");
            const uint16_t age = uint16_t(std::min(65535L, std::lround(k[0].get<double>() * 65535.0)));
            if (c.count > 0 && age < c.age[c.count - 1])
                return error("'" + key + "': keys in increasing age");
            if (!value(k[1], single))
                return;
            c.age[c.count] = age;
            c.value[c.count] = single;
            c.count++;
        }
        c.computeSpans();
        out = c;
    }
};

} // namespace

std::vector<std::string> findEffectFiles(const std::string &root)
{
    std::vector<std::string> files;
    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec))
        return files;
    for (const auto &e : fs::recursive_directory_iterator(root, ec))
        if (e.is_regular_file() && endsWith(e.path().filename().string(), EXTENSION))
            files.push_back(slashes(e.path().string()));
    std::sort(files.begin(), files.end());
    return files;
}

std::string effectName(const std::string &root, const std::string &path)
{
    const std::string relative = slashes(fs::path(path).lexically_relative(root).string());
    return endsWith(relative, EXTENSION) ? relative.substr(0, relative.size() - std::string(EXTENSION).size())
                                         : relative;
}

bool parseEffect(const std::string &path, const std::string &text, const std::vector<std::string> &textureNames,
                 ConvertedEffect &out, std::vector<std::string> &errors)
{
    const size_t errorsBefore = errors.size();
    auto fileError = [&](const std::string &message) { errors.push_back(path + ": error: " + message); };
    const json doc = json::parse(text, nullptr, false, true); // allow // comments
    if (doc.is_discarded() || !doc.is_object())
    {
        fileError("not a JSON object");
        return false;
    }
    out.texture.clear();
    out.layers.clear();
    out.layerNames.clear();
    for (const auto &[key, v] : doc.items())
    {
        if (key == "texture")
        {
            if (!v.is_string())
                fileError("'texture': an art name, like \"sparks\"");
            else if (!textureNames.empty() &&
                     std::find(textureNames.begin(), textureNames.end(), v.get<std::string>()) == textureNames.end())
                fileError("'texture': no art named \"" + v.get<std::string>() + "\" (art/NAME.png or .aseprite)");
            else
                out.texture = v.get<std::string>();
        }
        else if (key != "layers")
            fileError("unknown key '" + key + "' (the keys are texture and layers)");
    }
    const auto layers = doc.find("layers");
    if (layers == doc.end() || !layers->is_array() || layers->empty())
    {
        fileError("'layers': a list of at least one layer, each { \"name\": \"...\", ... }");
        return false;
    }

    std::set<std::string> names;
    for (size_t i = 0; i < layers->size(); i++)
    {
        const json &layer = (*layers)[i];
        std::string layerName = "layer " + std::to_string(i + 1);
        if (layer.is_object() && layer.contains("name") && layer["name"].is_string())
            layerName = layer["name"].get<std::string>();
        const std::function<void(const std::string &)> error = [&](const std::string &message) {
            errors.push_back(path + ": error: " + layerName + ": " + message);
        };
        if (!layer.is_object())
        {
            error("a layer is an object, { \"name\": \"...\", ... }");
            continue;
        }
        if (!layer.contains("name") || !layer["name"].is_string() || layerName.empty() ||
            layerName.find('/') != std::string::npos)
            error("'name': the layer's name, without '/' (it is named \"EFFECT/NAME\" from code)");
        else if (!names.insert(layerName).second)
            error("two layers have this name");

        ParticleLayerData d;
        double spreadDegrees = 0;
        for (const auto &[key, v] : layer.items())
        {
            const LayerReader r{v, key, error};
            if (key == "name")
                continue;
            else if (key == "rate")
                r.fx(0, 1000, d.rate, "particles per second, 0 .. 1000");
            else if (key == "burst")
                r.integer(0, 2048, d.burst, "a whole number of particles, 0 .. 2048");
            else if (key == "shape")
                r.choice(SHAPE_NAMES, d.shape);
            else if (key == "radius")
                r.fx(0, 64, d.radius, "metres, 0 .. 64");
            else if (key == "surfaceOnly")
                r.flag(d.surfaceOnly);
            else if (key == "lineEnd")
                r.vector(64, d.lineEnd);
            else if (key == "direction")
                r.vector(64, d.direction);
            else if (key == "spread")
                r.number(0, 180, spreadDegrees, "degrees from the direction, 0 .. 180");
            else if (key == "speed")
                r.fx(-100, 100, d.speed, "metres per second, -100 .. 100");
            else if (key == "speedSpread")
                r.fx(0, 100, d.speedSpread, "metres per second, 0 .. 100");
            else if (key == "radialSpeed")
                r.fx(-100, 100, d.radialSpeed, "metres per second, -100 .. 100");
            else if (key == "lifetime")
                r.fx(0.02, 30, d.lifetime, "seconds, 0.02 .. 30");
            else if (key == "lifetimeSpread")
                r.fx(0, 30, d.lifetimeSpread, "seconds, 0 .. 30");
            else if (key == "gravity")
                r.vector(100, d.gravity);
            else if (key == "drag")
                r.fx(0, 60, d.drag, "the fraction of speed lost per second, 0 .. 60");
            else if (key == "size")
                r.curve(d.size, [&](const json &x, int32_t &raw) {
                    if (!x.is_number() || x.get<double>() < 0 || x.get<double>() > 16)
                    {
                        error("'size': metres, 0 .. 16");
                        return false;
                    }
                    raw = int32_t(std::lround(x.get<double>() * 4096));
                    return true;
                }, "size");
            else if (key == "colour")
                r.curve(d.colour, [&](const json &x, int32_t &rgb) {
                    Color c;
                    if (!x.is_string() || !parseColor(x.get<std::string>(), c))
                    {
                        error("'colour': a colour like \"#ffcc00\"");
                        return false;
                    }
                    rgb = int32_t(c.value & 0x7FFF);
                    return true;
                }, "colour");
            else if (key == "alpha")
                r.curve(d.alpha, [&](const json &x, int32_t &alpha) {
                    if (!x.is_number() || x.get<double>() < 0 || x.get<double>() > 1)
                    {
                        error("'alpha': 0 (invisible) .. 1 (opaque)");
                        return false;
                    }
                    alpha = int32_t(std::lround(x.get<double>() * 31));
                    return true;
                }, "alpha");
            else if (key == "firstFrame")
                r.integer(0, 255, d.firstFrame, "a frame number, 0 .. 255");
            else if (key == "frameCount")
                r.integer(1, 255, d.frameCount, "a number of frames, 1 .. 255");
            else if (key == "frameRate")
                r.fx(0, 60, d.frameRate, "frames per second, 0 .. 60 (0: once over the lifetime)");
            else if (key == "randomFirstFrame")
                r.flag(d.randomFirstFrame);
            else if (key == "blend")
                r.choice(BLEND_NAMES, d.blend);
            else if (key == "align")
                r.choice(ALIGN_NAMES, d.align);
            else if (key == "stretch")
                r.fx(0, 16, d.stretch, "extra length per metre per second, 0 .. 16");
            else if (key == "polygonIds")
            {
                if (!v.is_array() || v.size() != 2 || !v[0].is_number_integer() || !v[1].is_number_integer() ||
                    v[0].get<int>() < 0 || v[1].get<int>() > 63 || v[0].get<int>() > v[1].get<int>())
                    error("'polygonIds': [first, last], 0 .. 63 (one ID: [50, 50])");
                else
                {
                    d.idFirst = uint8_t(v[0].get<int>());
                    d.idLast = uint8_t(v[1].get<int>());
                }
            }
            else
                error("unknown key '" + key + "' (the keys are " + joined(LAYER_KEYS) + ")");
        }
        d.spread = int(std::lround(spreadDegrees * 32768.0 / 360.0));
        if (d.rate == 0 && d.burst == 0)
            error("it emits nothing: give it a 'rate' (per second) or a 'burst'");
        if (d.lifetimeSpread >= d.lifetime)
            error("'lifetimeSpread' must be less than 'lifetime'");
        if (d.firstFrame + d.frameCount > 256)
            error("'firstFrame' + 'frameCount' past frame 255");
        if (d.shape == ParticleShape::Line && d.lineEnd == Vector3::ZERO)
            error("a Line needs 'lineEnd', the far end from the emitter, e.g. [0, 2, 0]");
        if (d.direction == Vector3::ZERO)
            error("'direction' can't be [0, 0, 0]");
        out.layerNames.push_back(layerName);
        out.layers.push_back(d);
    }
    return errors.size() == errorsBefore;
}

std::string effectsToCpp(const std::vector<ConvertedEffect> &effects)
{
    std::string s = "// Generated by dlscene from effects/*.effect.json (duality/asset_pipeline/models/effect_converter.h).\n"
                    "#include \"duality/render/3d/particles/particle_effect.h\"\n\nnamespace {\n";
    for (const ConvertedEffect &e : effects)
    {
        const std::string id = identifierFor(e.name);
        s += "\nconst ParticleLayerData " + id + "_layers[] = {\n";
        for (size_t i = 0; i < e.layers.size(); i++)
        {
            const ParticleLayerData &d = e.layers[i];
            s += "    {.name = \"" + e.layerNames[i] + "\", .rate = " + fxCpp(d.rate) +
                 ", .burst = " + std::to_string(d.burst) + ", .shape = ParticleShape::" + SHAPE_NAMES[int(d.shape)] +
                 ", .surfaceOnly = " + (d.surfaceOnly ? "true" : "false") + ", .radius = " + fxCpp(d.radius) +
                 ",\n     .lineEnd = " + vectorCpp(d.lineEnd) + ", .direction = " + vectorCpp(d.direction) +
                 ", .spread = " + std::to_string(d.spread) + ",\n     .speed = " + fxCpp(d.speed) +
                 ", .speedSpread = " + fxCpp(d.speedSpread) + ", .radialSpeed = " + fxCpp(d.radialSpeed) +
                 ", .lifetime = " + fxCpp(d.lifetime) + ", .lifetimeSpread = " + fxCpp(d.lifetimeSpread) +
                 ",\n     .gravity = " + vectorCpp(d.gravity) + ", .drag = " + fxCpp(d.drag) +
                 ",\n     .size = " + curveCpp(d.size) + ", .colour = " + curveCpp(d.colour) +
                 ", .alpha = " + curveCpp(d.alpha) + ",\n     .firstFrame = " + std::to_string(d.firstFrame) +
                 ", .frameCount = " + std::to_string(d.frameCount) + ", .frameRate = " + fxCpp(d.frameRate) +
                 ", .randomFirstFrame = " + (d.randomFirstFrame ? "true" : "false") +
                 ", .blend = ParticleBlend::" + BLEND_NAMES[int(d.blend)] + ", .align = ParticleAlign::" +
                 ALIGN_NAMES[int(d.align)] + ", .stretch = " + fxCpp(d.stretch) +
                 ", .idFirst = " + std::to_string(d.idFirst) + ", .idLast = " + std::to_string(d.idLast) + "},\n";
        }
        s += "};\nParticleEffect " + id + "(\"" + e.name + "\", " + id + "_layers, " + std::to_string(e.layers.size()) +
             ", \"" + e.texture + "\");\n";
    }
    return s + "\n} // namespace\n";
}

GeneratedCpp makeEffectsCpp(const std::string &effectRoot, const std::string &artRoot)
{
    GeneratedCpp out;
    std::vector<std::string> textureNames;
    if (!artRoot.empty())
        for (const std::string &file : findArtFiles(artRoot))
            textureNames.push_back(artName(artRoot, file));
    for (const Texture *t = Texture::first(); t; t = t->next())
        textureNames.push_back(t->name());
    std::vector<ConvertedEffect> effects;
    for (const std::string &file : findEffectFiles(effectRoot))
    {
        std::string text;
        if (!readTextFile(file, text))
        {
            out.errors.push_back(file + ": error: can't read the file");
            continue;
        }
        ConvertedEffect e;
        e.name = effectName(effectRoot, file);
        if (parseEffect(file, text, textureNames, e, out.errors))
            effects.push_back(e);
    }
    if (out.ok())
        out.cpp = effectsToCpp(effects);
    return out;
}
