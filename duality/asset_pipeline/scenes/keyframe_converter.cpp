#include "duality/asset_pipeline/scenes/keyframe_converter.h"

#include "duality/asset_pipeline/project/color_text.h"
#include "duality/asset_pipeline/project/text_file.h"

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

constexpr const char *EXTENSION = ".anim.json";
constexpr int FPS = 60;
constexpr int MAX_FRAMES = 65535; // a key's frame is 16 bits: about 18 minutes
constexpr double FX12_LIMIT = 524288.0;

constexpr const char *TRANS_NAMES[] = {"Linear", "Sine", "Quad", "Cubic", "Back", "Bounce", "Elastic"};
constexpr const char *EASE_NAMES[] = {"In", "Out", "InOut", "OutIn"};
constexpr const char *KIND_NAMES[] = {"Int", "Fx12", "Vector2", "Color", "Bool", "Vector3", "EulerAngles", "Enum"};
constexpr const char *TRACK_KIND_NAMES[] = {"Value", "Step", "Method"};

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
int indexOf(const char *const (&names)[N], const std::string &name)
{
    for (size_t i = 0; i < N; i++)
        if (name == names[i])
            return int(i);
    return -1;
}

template <size_t N>
std::string joined(const char *const (&names)[N])
{
    std::string s;
    for (size_t i = 0; i < N; i++)
        s += (i ? ", " : "") + std::string(names[i]);
    return s;
}

int32_t raw(double d) { return int32_t(std::llround(d * 4096)); }

std::string quoted(const std::string &s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string identifierFor(const std::string &name)
{
    std::string id = "keyframes_";
    for (char c : name)
        id += std::isalnum(uint8_t(c)) ? c : '_';
    return id;
}

// One key's value for `p`, in scene files' notation; false (and `problem`) if it doesn't fit.
bool readValue(const Property &p, const json &v, PackedValue &out, std::string &problem)
{
    auto number = [](const json &x) { return x.is_number() && std::fabs(x.get<double>()) < FX12_LIMIT; };
    switch (p.type)
    {
    case PropType::Int:
        if (!v.is_number_integer() || v.get<int64_t>() < INT32_MIN || v.get<int64_t>() > INT32_MAX)
            return problem = "a whole number", false;
        out.a = int32_t(v.get<int64_t>());
        return true;
    case PropType::Bool:
        if (!v.is_boolean())
            return problem = "true or false", false;
        out.a = v.get<bool>();
        return true;
    case PropType::Fx12:
        if (!number(v))
            return problem = "a number below 524288 in size", false;
        out.a = raw(v.get<double>());
        return true;
    case PropType::Angle:
        if (!v.is_number() || std::fabs(v.get<double>()) > 3600000)
            return problem = "an angle in degrees", false;
        out.a = int32_t(std::llround(v.get<double>() * 32768.0 / 360.0)); // not wrapped: 720 is two turns
        return true;
    case PropType::Vector2:
        if (!v.is_array() || v.size() != 2 || !number(v[0]) || !number(v[1]))
            return problem = "[x, y]", false;
        out = {raw(v[0].get<double>()), raw(v[1].get<double>())};
        return true;
    case PropType::Vector3:
        if (!v.is_array() || v.size() != 3 || !number(v[0]) || !number(v[1]) || !number(v[2]))
            return problem = "[x, y, z]", false;
        out = {raw(v[0].get<double>()), raw(v[1].get<double>()), raw(v[2].get<double>())};
        return true;
    case PropType::EulerAngles:
        if (!v.is_array() || v.size() != 3 || !v[0].is_number() || !v[1].is_number() || !v[2].is_number())
            return problem = "[x, y, z] in degrees", false;
        for (int i = 0; i < 3; i++)
            (i == 0 ? out.a : i == 1 ? out.b : out.c) = int32_t(std::llround(v[i].get<double>() * 32768.0 / 360.0));
        return true;
    case PropType::Color:
    {
        Color c;
        if (!v.is_string() || !parseColor(v.get<std::string>(), c))
            return problem = "a colour like \"#ffcc00\" (or \"#ffcc0080\": half see-through)", false;
        out = {c.value, c.alpha, c.boost};
        return true;
    }
    case PropType::Enum:
    {
        const EnumValue *e = v.is_string() ? p.enumInfo->find(v.get<std::string>().c_str()) : nullptr;
        if (!e)
        {
            problem = "one of";
            for (int i = 0; i < p.enumInfo->count; i++)
                problem += std::string(i ? ", " : " ") + p.enumInfo->values[i].name;
            return false;
        }
        out.a = e->value;
        return true;
    }
    default:
        return problem = "(not animated)", false;
    }
}

// One track; problems through `error`.
bool readTrack(const json &t, int length, ConvertedKeyframeTrack &out,
               const std::function<void(const std::string &)> &error)
{
    if (!t.is_object())
        return error("a track is an object, { \"node\": ..., \"type\": ..., \"property\": ..., \"keys\": [...] }"), false;
    for (const auto &[key, v] : t.items())
        if (key != "node" && key != "type" && key != "property" && key != "method" && key != "step" && key != "keys")
            return error("unknown key '" + key + "' (the keys are node, type, property or method, step, keys)"), false;
    if (!t.contains("node") || !t["node"].is_string() || t["node"].get<std::string>().empty())
        return error("'node': the node's path from the AnimationPlayer's parent (\".\" for the parent)"), false;
    out.path = t["node"].get<std::string>();
    const auto where = [&](const std::string &m) { error("track '" + out.path + "': " + m); };
    if (!t.contains("type") || !t["type"].is_string())
        return where("'type': the node's type, like \"Sprite2D\""), false;
    out.type = t["type"].get<std::string>();
    const TypeInfo *type = registry::find(out.type.c_str());
    if (!type)
        return where("no node type '" + out.type + "'"), false;
    const bool isMethod = t.contains("method");
    if (isMethod == t.contains("property"))
        return where("give a 'property' or a 'method', not both"), false;

    const Property *property = nullptr;
    const MethodInfo *method = nullptr;
    const json &member = isMethod ? t["method"] : t["property"];
    if (!member.is_string())
        return where(std::string("'") + (isMethod ? "method" : "property") + "': a name"), false;
    out.member = member.get<std::string>();
    if (isMethod)
    {
        method = type->findMethod(core::hashName(out.member.c_str()));
        if (!method || !method->call)
            return where(out.type + " has no method '" + out.member + "' without arguments"), false;
        out.kind = KeyframeTrackKind::Method;
    }
    else
    {
        property = type->findProperty(out.member.c_str());
        if (!property)
            return where(out.type + " has no property '" + out.member + "'"), false;
        if (!packedKindOf(property->type, out.packed))
            return where(out.type + "." + out.member + " is a " + propTypeName(property->type) +
                         ", which can't be animated (numbers, vectors, angles, colours, true/false and choices can)"),
                   false;
        out.kind = t.contains("step") && t["step"].is_boolean() && t["step"].get<bool>() ? KeyframeTrackKind::Step
                                                                                         : KeyframeTrackKind::Value;
    }
    if (t.contains("step") && (!t["step"].is_boolean() || isMethod))
        return where("'step': true or false, on a property track"), false;

    if (!t.contains("keys") || !t["keys"].is_array() || t["keys"].empty())
        return where("'keys': a list of at least one key, { \"time\": seconds, ... }"), false;
    bool ok = true;
    for (const json &k : t["keys"])
    {
        if (!k.is_object() || !k.contains("time") || !k["time"].is_number())
        {
            where("each key is { \"time\": seconds" + std::string(isMethod ? "" : ", \"value\": ...") + " }");
            ok = false;
            continue;
        }
        Keyframe key{};
        key.trans = Trans::Linear;
        key.ease = Ease::InOut;
        const long frame = std::lround(k["time"].get<double>() * FPS);
        if (frame < 0 || frame > length)
        {
            where("a key at " + std::to_string(k["time"].get<double>()) + " s, outside the animation (0 .. its length)");
            ok = false;
            continue;
        }
        key.frame = uint16_t(frame);
        if (!out.keys.empty() && key.frame <= out.keys.back().frame)
        {
            where("keys in increasing time, at least a frame (1/60 s) apart");
            ok = false;
            continue;
        }
        for (const auto &[name, v] : k.items())
        {
            if (name == "time")
                continue;
            if (isMethod)
            {
                where("a method key has only a time");
                ok = false;
            }
            else if (name == "value")
            {
                std::string problem;
                if (!readValue(*property, v, key.value, problem))
                {
                    where(out.member + ": expected " + problem + ", got " + v.dump());
                    ok = false;
                }
            }
            else if (name == "trans" || name == "ease")
            {
                const int i = v.is_string() ? (name == "trans" ? indexOf(TRANS_NAMES, v.get<std::string>())
                                                               : indexOf(EASE_NAMES, v.get<std::string>()))
                                            : -1;
                if (i < 0)
                {
                    where("'" + name + "': one of " + (name == "trans" ? joined(TRANS_NAMES) : joined(EASE_NAMES)));
                    ok = false;
                }
                else if (name == "trans")
                    key.trans = Trans(i);
                else
                    key.ease = Ease(i);
            }
            else
            {
                where("unknown key '" + name + "' in a key (the keys are time, value, trans, ease)");
                ok = false;
            }
        }
        if (!isMethod && !k.contains("value"))
        {
            where("a key at " + std::to_string(k["time"].get<double>()) + " s has no 'value'");
            ok = false;
        }
        out.keys.push_back(key);
    }
    return ok;
}

} // namespace

std::vector<std::string> findKeyframeFiles(const std::string &root)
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

std::string keyframeLibraryName(const std::string &root, const std::string &path)
{
    const std::string relative = slashes(fs::path(path).lexically_relative(root).string());
    return endsWith(relative, EXTENSION) ? relative.substr(0, relative.size() - std::string(EXTENSION).size())
                                         : relative;
}

bool parseKeyframeFile(const std::string &path, const std::string &text, const std::string &library,
                       std::vector<ConvertedKeyframeAnimation> &out, std::vector<std::string> &errors)
{
    const size_t errorsBefore = errors.size();
    auto fileError = [&](const std::string &message) { errors.push_back(path + ": error: " + message); };
    const json doc = json::parse(text, nullptr, false, true); // allow // comments
    if (doc.is_discarded() || !doc.is_object())
    {
        fileError("not a JSON object");
        return false;
    }
    for (const auto &[key, v] : doc.items())
        if (key != "animations")
            fileError("unknown key '" + key + "' (the file has one: animations)");
    const auto list = doc.find("animations");
    if (list == doc.end() || !list->is_array() || list->empty())
    {
        fileError("'animations': a list of at least one, each { \"name\": ..., \"length\": seconds, \"tracks\": [...] }");
        return false;
    }
    std::set<std::string> names;
    for (size_t i = 0; i < list->size(); i++)
    {
        const json &a = (*list)[i];
        std::string name = "animation " + std::to_string(i + 1);
        if (a.is_object() && a.contains("name") && a["name"].is_string())
            name = a["name"].get<std::string>();
        const std::function<void(const std::string &)> error = [&](const std::string &message) {
            errors.push_back(path + ": error: " + name + ": " + message);
        };
        if (!a.is_object())
        {
            error("an animation is an object, { \"name\": ..., \"length\": seconds, \"tracks\": [...] }");
            continue;
        }
        if (!a.contains("name") || !a["name"].is_string() || name.empty() || name.find('/') != std::string::npos)
            error("'name': the animation's name, without '/' (play() takes it)");
        else if (!names.insert(name).second)
            error("two animations have this name");
        for (const auto &[key, v] : a.items())
            if (key != "name" && key != "length" && key != "loop" && key != "tracks")
                error("unknown key '" + key + "' (the keys are name, length, loop, tracks)");

        ConvertedKeyframeAnimation c;
        c.name = library + "/" + name;
        if (!a.contains("length") || !a["length"].is_number() || a["length"].get<double>() <= 0 ||
            std::lround(a["length"].get<double>() * FPS) < 1 || std::lround(a["length"].get<double>() * FPS) > MAX_FRAMES)
        {
            error("'length': seconds, 1/60 .. 1092");
            continue;
        }
        c.length = int(std::lround(a["length"].get<double>() * FPS));
        if (a.contains("loop"))
        {
            if (!a["loop"].is_boolean())
                error("'loop': true or false");
            else
                c.loop = a["loop"].get<bool>();
        }
        if (!a.contains("tracks") || !a["tracks"].is_array())
        {
            error("'tracks': a list (it may be empty)");
            continue;
        }
        for (const json &t : a["tracks"])
        {
            ConvertedKeyframeTrack track;
            if (readTrack(t, c.length, track, error))
                c.tracks.push_back(track);
        }
        out.push_back(c);
    }
    return errors.size() == errorsBefore;
}

std::string keyframesToCpp(const std::vector<ConvertedKeyframeAnimation> &animations)
{
    std::string s = "// Generated by dlscene from animations/*.anim.json (duality/asset_pipeline/scenes/keyframe_converter.h).\n"
                    "#include \"duality/core/hash.h\"\n"
                    "#include \"duality/nodes/tree/keyframe_animation.h\"\n\nnamespace {\n";
    for (const ConvertedKeyframeAnimation &a : animations)
    {
        const std::string id = identifierFor(a.name);
        for (size_t t = 0; t < a.tracks.size(); t++)
        {
            s += "\nconst Keyframe " + id + "_keys" + std::to_string(t) + "[] = {\n";
            for (const Keyframe &k : a.tracks[t].keys)
                s += "    {" + std::to_string(k.frame) + ", Trans::" + TRANS_NAMES[int(k.trans)] + ", Ease::" +
                     EASE_NAMES[int(k.ease)] + ", {" + std::to_string(k.value.a) + ", " + std::to_string(k.value.b) +
                     ", " + std::to_string(k.value.c) + "}},\n";
            s += "};\n";
        }
        if (!a.tracks.empty())
        {
            s += "const KeyframeTrack " + id + "_tracks[] = {\n";
            for (size_t t = 0; t < a.tracks.size(); t++)
            {
                const ConvertedKeyframeTrack &tr = a.tracks[t];
                s += "    {" + quoted(tr.path) + ", core::hashName(" + quoted(tr.type) + "), core::hashName(" +
                     quoted(tr.member) + "), KeyframeTrackKind::" + TRACK_KIND_NAMES[int(tr.kind)] +
                     ", PackedKind::" + KIND_NAMES[int(tr.packed)] + ", " + id + "_keys" + std::to_string(t) + ", " +
                     std::to_string(tr.keys.size()) + "},\n";
            }
            s += "};\n";
        }
        s += "const KeyframeAnimation " + id + "_animation{" + quoted(a.name) + ", core::hashName(" + quoted(a.name) +
             "), " + std::to_string(a.length) + ", " + (a.loop ? "true" : "false") + ", " +
             (a.tracks.empty() ? std::string("nullptr") : id + "_tracks") + ", " + std::to_string(a.tracks.size()) +
             "};\nKeyframeAnimationEntry " + id + "_entry(" + id + "_animation);\n";
    }
    return s + "\n} // namespace\n";
}

GeneratedCpp makeKeyframesCpp(const std::string &root)
{
    GeneratedCpp out;
    std::vector<ConvertedKeyframeAnimation> animations;
    for (const std::string &file : findKeyframeFiles(root))
    {
        std::string text;
        if (!readTextFile(file, text))
        {
            out.errors.push_back(file + ": error: can't read the file");
            continue;
        }
        parseKeyframeFile(file, text, keyframeLibraryName(root, file), animations, out.errors);
    }
    if (out.ok())
        out.cpp = keyframesToCpp(animations);
    return out;
}
