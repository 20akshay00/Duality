#include "editor/app/editor_icons.h"

#include "editor/document/utf8_path.h"
#include "editor/project/type_catalog.h"
#include "third_party/lodepng/lodepng.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace {

bool readIcon(const std::filesystem::path &path, EditorIcon &icon, std::string &problem)
{
    std::ifstream in(path, std::ios::binary);
    const std::vector<unsigned char> file{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::vector<unsigned char> rgba;
    unsigned w = 0, h = 0;
    if (const unsigned error = lodepng::decode(rgba, w, h, file))
    {
        problem = lodepng_error_text(error);
        return false;
    }
    if (w != 16 || h != 16)
    {
        problem = "an icon is 16x16 pixels, this is " + std::to_string(w) + "x" + std::to_string(h);
        return false;
    }
    for (int i = 0; i < 256; i++)
        icon.pixels[i] = IM_COL32(rgba[size_t(i) * 4], rgba[size_t(i) * 4 + 1], rgba[size_t(i) * 4 + 2], rgba[size_t(i) * 4 + 3]);
    return true;
}

void readFolder(const std::filesystem::path &folder, std::map<std::string, EditorIcon> &out, std::vector<std::string> &messages)
{
    std::error_code ec;
    for (const auto &entry : std::filesystem::directory_iterator(folder, ec))
    {
        if (entry.path().extension() != ".png")
            continue;
        EditorIcon icon;
        std::string problem;
        if (readIcon(entry.path(), icon, problem))
            out[utf8Text(entry.path().stem())] = icon;
        else
            messages.push_back(utf8Text(entry.path()) + ": " + problem);
    }
    if (ec)
        messages.push_back(utf8Text(folder) + ": can't read the icons (" + ec.message() + ")");
}

ImU32 multiply(ImU32 a, ImU32 b)
{
    auto ch = [](ImU32 c, int shift) { return (c >> shift) & 0xFF; };
    ImU32 out = 0;
    for (int shift : {IM_COL32_R_SHIFT, IM_COL32_G_SHIFT, IM_COL32_B_SHIFT, IM_COL32_A_SHIFT})
        out |= (ch(a, shift) * ch(b, shift) / 255) << shift;
    return out;
}

} // namespace

void EditorIcons::load(const std::string &folder, std::vector<std::string> &messages)
{
    const std::filesystem::path root = utf8Path(folder);
    nodes_.clear();
    ui_.clear();
    files_.clear();
    readFolder(root / "nodes", nodes_, messages);
    readFolder(root / "ui", ui_, messages);
    readFolder(root / "files", files_, messages);
    std::string problem;
    if (!readIcon(root / "app" / "logo.png", logo_, problem))
        messages.push_back(folder + "/app/logo.png: " + problem);
}

const EditorIcon &EditorIcons::node(const std::string &type, const TypeCatalog &catalog) const
{
    auto find = [&](const std::string &name) -> const EditorIcon * {
        auto it = nodes_.find(name);
        return it == nodes_.end() ? nullptr : &it->second;
    };
    if (type.rfind("instance", 0) == 0)
        if (const EditorIcon *i = find("Instance"))
            return *i;
    std::string t = type;
    for (int guard = 0; guard < 32 && !t.empty(); guard++)
    {
        if (const EditorIcon *i = find(t))
            return *i;
        const CatalogType *c = catalog.find(t);
        t = c ? c->base : "";
    }
    const EditorIcon *node = find("Node");
    return node ? *node : empty_;
}

const EditorIcon &EditorIcons::ui(const std::string &name) const
{
    auto it = ui_.find(name);
    return it == ui_.end() ? empty_ : it->second;
}

const EditorIcon &EditorIcons::file(const std::string &name) const
{
    auto it = files_.find(name);
    if (it == files_.end())
        it = files_.find("file");
    return it == files_.end() ? empty_ : it->second;
}

EditorIcons &editorIcons()
{
    static EditorIcons icons;
    return icons;
}

float iconPixel() { return std::max(1.0f, std::round(ImGui::GetStyle().FontScaleDpi)); }

void drawIcon(ImDrawList *draw, ImVec2 at, const EditorIcon &icon, ImU32 tint, float alpha)
{
    const float p = iconPixel();
    at = {std::round(at.x), std::round(at.y)};
    const ImU32 fade = IM_COL32(255, 255, 255, int(std::clamp(alpha, 0.0f, 1.0f) * 255));
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16;)
        {
            // Runs of one colour as one rectangle.
            const ImU32 c = icon.pixels[y * 16 + x];
            int end = x + 1;
            while (end < 16 && icon.pixels[y * 16 + end] == c)
                end++;
            if ((c & IM_COL32_A_MASK) != 0)
            {
                ImU32 drawn = tint ? multiply(c, tint) : c;
                drawn = multiply(drawn, fade);
                draw->AddRectFilled({at.x + x * p, at.y + y * p}, {at.x + end * p, at.y + (y + 1) * p}, drawn);
            }
            x = end;
        }
}
