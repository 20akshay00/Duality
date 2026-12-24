#include "duality/asset_pipeline/models/material_converter.h"

#include "duality/asset_pipeline/project/color_text.h"
#include "duality/core/hash.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

constexpr const char *EXTENSION = ".material.json";

std::string slashes(std::string s)
{
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

bool endsWith(const std::string &s, const std::string &end)
{
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

template <class E, size_t N>
bool enumFrom(const json &v, const char *const (&names)[N], E &out)
{
    if (!v.is_string())
        return false;
    for (size_t i = 0; i < N; i++)
        if (v.get<std::string>() == names[i])
        {
            out = E(i);
            return true;
        }
    return false;
}

constexpr const char *SHADING_NAMES[] = {"Unshaded", "Lambert", "Toon", "Highlight"};
constexpr const char *CULL_NAMES[] = {"Back", "Front", "Disabled"};

std::string joined(const char *const *names, size_t count)
{
    std::string s;
    for (size_t i = 0; i < count; i++)
        s += (i ? ", " : "") + std::string(names[i]);
    return s;
}

// A number as fx12's raw value, or false.
bool fxFrom(const json &v, int32_t &raw)
{
    if (!v.is_number())
        return false;
    raw = int32_t(std::lround(v.get<double>() * 4096.0));
    return true;
}

std::string colourCpp(Color c)
{
    char text[64];
    std::snprintf(text, sizeof text, "Color(0x%04x, %d, 0x%04x)", c.value, c.alpha, c.boost);
    return text;
}

std::string fxCpp(fx12 v) { return "fx12::fromRaw(" + std::to_string(v.raw()) + ")"; }

std::string identifierFor(const std::string &name)
{
    std::string id = "material_";
    for (char c : name)
        id += std::isalnum(uint8_t(c)) ? c : '_';
    return id;
}

} // namespace

std::vector<std::string> findMaterialFiles(const std::string &root)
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

std::string materialName(const std::string &root, const std::string &path)
{
    const std::string relative = slashes(fs::path(path).lexically_relative(root).string());
    return endsWith(relative, EXTENSION) ? relative.substr(0, relative.size() - std::string(EXTENSION).size())
                                         : relative;
}

bool parseMaterial(const std::string &path, const std::string &text, const std::vector<std::string> &textureNames,
                   ConvertedMaterial &out, std::vector<std::string> &errors)
{
    const size_t errorsBefore = errors.size();
    auto error = [&](const std::string &message) { errors.push_back(path + ": error: " + message); };
    const json doc = json::parse(text, nullptr, false, true); // allow // comments
    if (doc.is_discarded() || !doc.is_object())
    {
        error("not a JSON object");
        return false;
    }
    StandardMaterial3D &m = out.material;
    m = StandardMaterial3D{};
    out.albedoTexture.clear();
    out.albedoViewport.clear();
    for (const auto &[key, v] : doc.items())
    {
        auto colour = [&](Color &target) {
            if (!v.is_string() || !parseColor(v.get<std::string>(), target))
                error("'" + key + "': a colour like \"#ffcc00\" (\"#ffcc0080\": half see-through)");
        };
        auto flag = [&](bool &target) {
            if (!v.is_boolean())
                return error("'" + key + "': true or false");
            target = v.get<bool>();
        };
        auto vector2 = [&](Vector2 &target) {
            int32_t x, y;
            if (!v.is_array() || v.size() != 2 || !fxFrom(v[0], x) || !fxFrom(v[1], y))
                return error("'" + key + "': two numbers, [x, y]");
            target = {fx12::fromRaw(x), fx12::fromRaw(y)};
        };
        if (key == "albedoColor")
            colour(m.albedoColor);
        else if (key == "albedoTexture")
        {
            if (v.is_null())
                continue;
            if (!v.is_string())
                error("'albedoTexture': a texture's name (its path under art/ without the extension)");
            else if (!textureNames.empty() &&
                     std::find(textureNames.begin(), textureNames.end(), v.get<std::string>()) == textureNames.end())
                error("'albedoTexture': unknown texture \"" + v.get<std::string>() + "\" (textures are images under art/)");
            else
                out.albedoTexture = v.get<std::string>();
        }
        else if (key == "albedoViewport")
        {
            if (v.is_null())
                continue;
            if (!v.is_string() || v.get<std::string>().empty())
                error("'albedoViewport': a SubViewport's name (its picture is the texture)");
            else
                out.albedoViewport = v.get<std::string>();
        }
        else if (key == "shadingMode")
        {
            if (!enumFrom(v, SHADING_NAMES, m.shadingMode))
                error("'shadingMode': one of " + joined(SHADING_NAMES, 4));
        }
        else if (key == "specular")
            colour(m.specular);
        else if (key == "emission")
            colour(m.emission);
        else if (key == "cullMode")
        {
            if (!enumFrom(v, CULL_NAMES, m.cullMode))
                error("'cullMode': one of " + joined(CULL_NAMES, 3));
        }
        else if (key == "uv1Scale")
            vector2(m.uv1Scale);
        else if (key == "uv1Offset")
            vector2(m.uv1Offset);
        else if (key == "textureRepeat")
            flag(m.textureRepeat);
        else if (key == "fog")
            flag(m.fog);
        else if (key == "depthTestEqual")
            flag(m.depthTestEqual);
        else if (key == "depthDrawTranslucent")
            flag(m.depthDrawTranslucent);
        else if (key == "wireframe")
            flag(m.wireframe);
        else if (key == "shadowVolume")
            flag(m.shadowVolume);
        else if (key == "outlineColor")
            colour(m.outlineColor);
        else if (key == "polygonId")
        {
            if (!v.is_number_integer() || v.get<int>() < 0 || v.get<int>() > 63)
                error("'polygonId': a whole number 0..63");
            else
                m.polygonId = uint8_t(v.get<int>());
        }
        else
            error("unknown key '" + key +
                  "' (albedoColor, albedoTexture, albedoViewport, shadingMode, specular, emission, cullMode, uv1Scale, uv1Offset, "
                  "textureRepeat, fog, depthTestEqual, depthDrawTranslucent, wireframe, polygonId, shadowVolume, outlineColor)");
    }
    return errors.size() == errorsBefore;
}

bool convertMaterialFile(const std::string &root, const std::string &path,
                         const std::vector<std::string> &textureNames, ConvertedMaterial &out,
                         std::vector<std::string> &errors)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        errors.push_back(path + ": error: can't read the file");
        return false;
    }
    std::stringstream text;
    text << file.rdbuf();
    out.name = materialName(root, path);
    return parseMaterial(path, text.str(), textureNames, out, errors);
}

std::string materialsToCpp(const std::vector<ConvertedMaterial> &materials)
{
    std::string cpp = "// Generated by dlscene from the .material.json files. Do not edit.\n\n"
                      "#include \"duality/render/3d/standard_material_3d.h\"\n\nnamespace {\n";
    for (const ConvertedMaterial &c : materials)
    {
        const StandardMaterial3D &m = c.material;
        const std::string id = identifierFor(c.name);
        cpp += "\n// " + c.name + "\nStandardMaterial3D " + id + "{\n";
        cpp += "    " + colourCpp(m.albedoColor) + ", nullptr, ShadingMode(" + std::to_string(int(m.shadingMode)) +
               "),\n";
        cpp += "    " + colourCpp(m.specular) + ", " + colourCpp(m.emission) + ", CullMode(" +
               std::to_string(int(m.cullMode)) + "),\n";
        cpp += "    {" + fxCpp(m.uv1Scale.x) + ", " + fxCpp(m.uv1Scale.y) + "}, {" + fxCpp(m.uv1Offset.x) + ", " +
               fxCpp(m.uv1Offset.y) + "},\n";
        auto b = [](bool v) { return v ? std::string("true") : std::string("false"); };
        cpp += "    " + b(m.textureRepeat) + ", " + b(m.fog) + ", " + b(m.depthTestEqual) + ", " +
               b(m.depthDrawTranslucent) + ", " + b(m.wireframe) + ", " + std::to_string(m.polygonId) +
               (c.albedoViewport.empty() ? std::string(", nullptr") : ", \"" + c.albedoViewport + "\"") +
               (m.outlineColor.alpha > 0 ? ", " + b(m.shadowVolume) + ", " + colourCpp(m.outlineColor)
                                         : std::string(m.shadowVolume ? ", true" : "")) +
               "};\n";
        char hash[16];
        std::snprintf(hash, sizeof hash, "0x%08lxu",
                      (unsigned long)(c.albedoTexture.empty() ? 0 : core::hashName(c.albedoTexture.c_str())));
        cpp += "MaterialEntry " + id + "_entry(\"" + c.name + "\", " + id + ", " + hash + ");\n";
    }
    cpp += "\n} // namespace\n";
    return cpp;
}

void RuntimeMaterials::load(const std::string &root, const std::vector<std::string> &textureNames,
                            std::vector<std::string> &errors)
{
    for (const std::string &file : findMaterialFiles(root))
    {
        ConvertedMaterial converted;
        if (convertMaterialFile(root, file, textureNames, converted, errors))
            add(converted);
    }
}

void RuntimeMaterials::add(const ConvertedMaterial &converted)
{
    Held &h = held_.emplace_back(Held{converted.name, converted.material, converted.albedoViewport});
    h.material.albedoViewport = h.albedoViewport.empty() ? nullptr : h.albedoViewport.c_str();
    const uint32_t texture = converted.albedoTexture.empty() ? 0 : core::hashName(converted.albedoTexture.c_str());
    entries_.emplace_back(h.name.c_str(), h.material, texture);
}

bool RuntimeMaterials::replace(const ConvertedMaterial &converted)
{
    auto entry = entries_.begin(); // one per held material, in the same order
    for (Held &h : held_)
    {
        if (h.name == converted.name)
        {
            h.material = converted.material;
            h.albedoViewport = converted.albedoViewport;
            h.material.albedoViewport = h.albedoViewport.empty() ? nullptr : h.albedoViewport.c_str();
            const uint32_t texture =
                converted.albedoTexture.empty() ? 0 : core::hashName(converted.albedoTexture.c_str());
            entry = entries_.erase(entry); // an entry's texture is fixed: a new one
            entries_.emplace(entry, h.name.c_str(), h.material, texture);
            return true;
        }
        ++entry;
    }
    return false;
}

void RuntimeMaterials::clear()
{
    entries_.clear(); // leave the list first
    held_.clear();
}

std::vector<std::string> RuntimeMaterials::names() const
{
    std::vector<std::string> names;
    for (const Held &h : held_)
        names.push_back(h.name);
    return names;
}
