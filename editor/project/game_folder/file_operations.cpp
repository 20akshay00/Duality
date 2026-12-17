#include "editor/project/game_folder/file_operations.h"

#include "duality/asset_pipeline/scenes/scene_file.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

namespace {

fs::path toPath(const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::string fromPath(const fs::path &p)
{
    const std::u8string u8 = p.generic_u8string();
    return std::string(u8.begin(), u8.end());
}

std::string join(const std::string &folder, const std::string &name) { return folder.empty() ? name : folder + "/" + name; }

std::string parentOf(const std::string &path)
{
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::string readText(const fs::path &p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// Which asset types' properties name a kind's assets: by the whole name, or (`inside`) by
// "NAME/part", a map's layer or a model's mesh, material or image.
struct NamingTypes
{
    std::vector<const char *> whole, inside;
};

NamingTypes namingTypes(ProjectFileKind kind)
{
    switch (kind)
    {
    case ProjectFileKind::Art: return {{"Texture"}, {}};
    case ProjectFileKind::Sound:
    case ProjectFileKind::Music: return {{"Sound"}, {}};
    case ProjectFileKind::Font: return {{"Font"}, {}};
    case ProjectFileKind::Material: return {{"Material"}, {}};
    case ProjectFileKind::Scene: return {{"Scene"}, {}};
    case ProjectFileKind::Map: return {{"Scene"}, {"TileMap"}};
    case ProjectFileKind::Model: return {{"Scene"}, {"Mesh", "Material", "Texture", "CollisionMesh"}};
    default: return {};
    }
}

// Scenes, maps and models are all scenes: "instance" and the start scenes name them.
bool isScene(ProjectFileKind kind)
{
    return kind == ProjectFileKind::Scene || kind == ProjectFileKind::Map || kind == ProjectFileKind::Model;
}

// `value` renamed by `r`, by the whole name or by "NAME/part" if `inside`; nullopt if untouched.
std::optional<std::string> renamed(const std::string &value, const AssetRename &r, bool inside)
{
    if (value == r.from)
        return r.to;
    if (inside && value.size() > r.from.size() && value.compare(0, r.from.size() + 1, r.from + "/") == 0)
        return r.to + value.substr(r.from.size());
    return std::nullopt;
}

// Renames in one props object; true if any changed.
bool renameProps(OrderedJson &props, const std::vector<AssetRename> &renames, const AssetProperties &properties)
{
    if (!props.is_object())
        return false;
    auto namedBy = [&](const char *type, const std::string &key) {
        const auto names = properties.find(type);
        return names != properties.end() && names->second.count(key) > 0;
    };
    bool changed = false;
    for (auto it = props.begin(); it != props.end(); ++it)
    {
        if (!it.value().is_string())
            continue;
        const std::string value = it.value().get<std::string>();
        for (const AssetRename &r : renames)
        {
            const NamingTypes types = namingTypes(r.kind);
            std::optional<std::string> to;
            for (const char *t : types.inside)
                if (!to && namedBy(t, it.key()))
                    to = renamed(value, r, true);
            for (const char *t : types.whole)
                if (!to && namedBy(t, it.key()))
                    to = renamed(value, r, false);
            if (to)
            {
                it.value() = *to;
                changed = true;
                break;
            }
        }
    }
    return changed;
}

// Replaces the string values of `keys` in a JSON text that `rename` changes, leaving the rest
// of the text (comments, layout) as it is. Names hold no quotes or backslashes.
std::optional<std::string> renameValues(const std::string &text, const std::set<std::string> &keys,
                                        const std::function<std::optional<std::string>(const std::string &)> &rename)
{
    static const std::regex pair(R"re("([A-Za-z0-9_]+)"(\s*:\s*)"([^"\\]*)")re");
    std::string out;
    bool changed = false;
    size_t last = 0;
    for (std::sregex_iterator it(text.begin(), text.end(), pair), end; it != end; ++it)
    {
        const std::smatch &m = *it;
        if (!keys.count(m[1].str()))
            continue;
        const std::optional<std::string> to = rename(m[3].str());
        if (!to)
            continue;
        out += text.substr(last, size_t(m.position(0)) - last);
        out += "\"" + m[1].str() + "\"" + m[2].str() + "\"" + *to + "\"";
        last = size_t(m.position(0) + m.length(0));
        changed = true;
    }
    if (!changed)
        return std::nullopt;
    return out + text.substr(last);
}

void writeText(const fs::path &p, const std::string &text) { std::ofstream(p, std::ios::binary) << text; }

} // namespace

std::string fileNameProblem(const std::string &name)
{
    if (name.empty() || name == "." || name == "..")
        return "a name is needed";
    if (name.find_first_of("/\\:*?\"<>|") != std::string::npos)
        return "a name can't have / \\ : * ? \" < > |";
    if (name.back() == ' ' || name.back() == '.')
        return "a name can't end in a space or a dot";
    return "";
}

std::string makeProjectFolder(const std::string &projectFolder, const std::string &parent, const std::string &name,
                              std::string &error)
{
    if ((error = fileNameProblem(name)), !error.empty())
        return "";
    const std::string path = join(parent, name);
    std::error_code ec;
    if (fs::exists(toPath(projectFolder) / toPath(path), ec))
    {
        error = path + " already exists";
        return "";
    }
    fs::create_directories(toPath(projectFolder) / toPath(path), ec);
    if (ec)
    {
        error = ec.message();
        return "";
    }
    return path;
}

std::string moveProjectEntry(const std::string &projectFolder, const std::string &path, const std::string &toFolder,
                             std::string &error)
{
    const std::string name = path.substr(path.rfind('/') + 1);
    const std::string to = join(toFolder, name);
    if (to == path)
        return path;
    if (toFolder == path || toFolder.rfind(path + "/", 0) == 0)
    {
        error = "a folder can't go inside itself";
        return "";
    }
    std::error_code ec;
    const fs::path root = toPath(projectFolder);
    if (fs::exists(root / toPath(to), ec))
    {
        error = to + " already exists";
        return "";
    }
    fs::rename(root / toPath(path), root / toPath(to), ec);
    if (ec)
    {
        error = ec.message();
        return "";
    }
    return to;
}

std::string renameProjectEntry(const std::string &projectFolder, const std::string &path, const std::string &newName,
                               std::string &error)
{
    if ((error = fileNameProblem(newName)), !error.empty())
        return "";
    const std::string to = join(parentOf(path), newName);
    if (to == path)
        return path;
    std::error_code ec;
    const fs::path root = toPath(projectFolder);
    // Only the case differs ("Robot.png" -> "robot.png"): Windows sees the same file.
    const bool sameFile = fs::exists(root / toPath(to), ec) && fs::equivalent(root / toPath(path), root / toPath(to), ec);
    if (fs::exists(root / toPath(to), ec) && !sameFile)
    {
        error = to + " already exists";
        return "";
    }
    fs::rename(root / toPath(path), root / toPath(to), ec);
    if (ec)
    {
        error = ec.message();
        return "";
    }
    return to;
}

std::vector<AssetRename> assetRenames(const std::string &projectFolder, const std::string &before,
                                      const std::string &after)
{
    std::vector<AssetRename> out;
    auto add = [&](const std::string &from, const std::string &to) {
        const ProjectFileKind kind = projectFileKind(to);
        const std::string a = projectAssetName(from, projectFileKind(from)), b = projectAssetName(to, kind);
        if (!a.empty() && !b.empty() && a != b && projectFileKind(from) == kind)
            out.push_back({kind, a, b});
    };
    std::error_code ec;
    const fs::path root = toPath(projectFolder);
    const fs::path moved = root / toPath(after);
    if (fs::is_directory(moved, ec))
    {
        for (fs::recursive_directory_iterator it(moved, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec))
            {
                const std::string inside = fromPath(fs::relative(it->path(), moved, ec));
                add(join(before, inside), join(after, inside));
            }
    }
    else
        add(before, after);
    return out;
}

std::vector<std::string> assetsLosingNames(const std::string &projectFolder, const std::string &before,
                                           const std::string &after)
{
    std::vector<std::string> out;
    auto check = [&](const std::string &from, const std::string &to) {
        const ProjectFileKind kind = projectFileKind(from);
        if (!projectAssetName(from, kind).empty() &&
            (projectFileKind(to) != kind || projectAssetName(to, kind).empty()))
            out.push_back(from);
    };
    std::error_code ec;
    const fs::path moving = toPath(projectFolder) / toPath(before);
    if (fs::is_directory(moving, ec))
    {
        for (fs::recursive_directory_iterator it(moving, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec))
            {
                const std::string inside = fromPath(fs::relative(it->path(), moving, ec));
                check(join(before, inside), join(after, inside));
            }
    }
    else
        check(before, after);
    return out;
}

std::vector<std::pair<std::string, std::string>> moveCompanions(const std::string &projectFolder,
                                                                const std::string &before, const std::string &after,
                                                                std::vector<std::string> &notes)
{
    std::vector<std::pair<std::string, std::string>> moved;
    const fs::path root = toPath(projectFolder);
    std::error_code ec;
    auto move = [&](const std::string &from, const std::string &to) {
        if (from == to || !fs::exists(root / toPath(from), ec))
            return;
        if (fs::exists(root / toPath(to), ec))
        {
            notes.push_back(from + " stays: " + to + " already exists");
            return;
        }
        fs::create_directories((root / toPath(to)).parent_path(), ec);
        fs::rename(root / toPath(from), root / toPath(to), ec);
        if (ec)
            notes.push_back(from + " stays: " + ec.message());
        else
            moved.emplace_back(from, to);
    };
    if (fs::is_directory(root / toPath(after), ec))
        return moved; // a folder's companions are inside it
    const std::string ext = after.substr(std::min(after.size(), after.rfind('.')));
    auto withoutExtension = [](const std::string &path) { return path.substr(0, path.rfind('.')); };
    if (ext != ".json" && after.find('.') != std::string::npos) // "robot.png" -> "robot.import.json"
        move(withoutExtension(before) + ".import.json", withoutExtension(after) + ".import.json");
    const std::string a = projectAssetName(before, ProjectFileKind::Model), b = projectAssetName(after, ProjectFileKind::Model);
    if (projectFileKind(after) == ProjectFileKind::Model && !a.empty() && !b.empty())
        move("materials/" + a, "materials/" + b);
    return moved;
}

bool renameInSceneFile(SceneFile &file, const std::vector<AssetRename> &renames, const AssetProperties &properties)
{
    bool changed = false;
    for (SceneFileEntry &e : file.nodes)
    {
        OrderedJson &n = e.value;
        if (!n.is_object())
            continue;
        if (n.contains("instance") && n["instance"].is_string())
            for (const AssetRename &r : renames)
                if (isScene(r.kind) && n["instance"] == r.from)
                {
                    n["instance"] = r.to;
                    changed = true;
                }
        if (n.contains("props"))
            changed |= renameProps(n["props"], renames, properties);
        if (n.contains("overrides") && n["overrides"].is_object())
            for (auto it = n["overrides"].begin(); it != n["overrides"].end(); ++it)
                changed |= renameProps(it.value(), renames, properties);
    }
    return changed;
}

std::optional<std::string> renameInScene(const std::string &sceneText, const std::vector<AssetRename> &renames,
                                         const AssetProperties &properties)
{
    SceneFile file;
    std::string error;
    if (renames.empty() || !readSceneFile(sceneText, file, error) || !renameInSceneFile(file, renames, properties))
        return std::nullopt;
    return writeSceneFile(file);
}

std::vector<std::string> renameInScenes(const std::string &projectFolder, const std::vector<AssetRename> &renames,
                                        const AssetProperties &properties, const std::set<std::string> &skip)
{
    std::vector<std::string> changed;
    std::error_code ec;
    for (fs::directory_iterator it(toPath(projectFolder) / "scenes", ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string name = fromPath(it->path().filename());
        if (!it->is_regular_file(ec) || name.size() <= 11 || name.compare(name.size() - 11, 11, ".scene.json") != 0 ||
            skip.count("scenes/" + name))
            continue;
        if (const std::optional<std::string> text = renameInScene(readText(it->path()), renames, properties))
        {
            writeText(it->path(), *text);
            changed.push_back(name.substr(0, name.size() - 11));
        }
    }
    return changed;
}

std::optional<std::string> renameInMaterial(const std::string &text, const std::vector<AssetRename> &renames)
{
    return renameValues(text, {"albedoTexture"}, [&](const std::string &value) -> std::optional<std::string> {
        for (const AssetRename &r : renames)
            if (r.kind == ProjectFileKind::Art || r.kind == ProjectFileKind::Model)
                if (std::optional<std::string> to = renamed(value, r, r.kind == ProjectFileKind::Model))
                    return to;
        return std::nullopt;
    });
}

std::optional<std::string> renameInEffect(const std::string &text, const std::vector<AssetRename> &renames)
{
    return renameValues(text, {"texture"}, [&](const std::string &value) -> std::optional<std::string> {
        for (const AssetRename &r : renames)
            if (r.kind == ProjectFileKind::Art && value == r.from)
                return r.to;
        return std::nullopt;
    });
}

std::optional<std::string> renameInProjectSettings(const std::string &text, const std::vector<AssetRename> &renames)
{
    return renameValues(text, {"startScene", "startSceneOther"}, [&](const std::string &value) -> std::optional<std::string> {
        for (const AssetRename &r : renames)
            if (isScene(r.kind) && value == r.from)
                return r.to;
        return std::nullopt;
    });
}

std::vector<std::string> renameInAssetFiles(const std::string &projectFolder, const std::vector<AssetRename> &renames)
{
    std::vector<std::string> changed;
    std::error_code ec;
    const fs::path root = toPath(projectFolder);
    auto each = [&](const char *folder, const std::string &suffix,
                    std::optional<std::string> (*rename)(const std::string &, const std::vector<AssetRename> &)) {
        for (fs::recursive_directory_iterator it(root / folder, ec), end; !ec && it != end; it.increment(ec))
        {
            const std::string path = fromPath(fs::relative(it->path(), root, ec));
            if (!it->is_regular_file(ec) || path.size() <= suffix.size() ||
                path.compare(path.size() - suffix.size(), suffix.size(), suffix) != 0)
                continue;
            if (const std::optional<std::string> text = rename(readText(it->path()), renames))
            {
                writeText(it->path(), *text);
                changed.push_back(path);
            }
        }
        ec.clear();
    };
    each("materials", ".material.json", renameInMaterial);
    each("effects", ".effect.json", renameInEffect);
    if (fs::is_regular_file(root / "project.json", ec))
        if (const std::optional<std::string> text = renameInProjectSettings(readText(root / "project.json"), renames))
        {
            writeText(root / "project.json", *text);
            changed.push_back("project.json");
        }
    return changed;
}

std::vector<std::string> sourcesQuoting(const std::string &projectFolder, const std::vector<AssetRename> &renames)
{
    std::vector<std::string> out;
    std::error_code ec;
    const fs::path root = toPath(projectFolder);
    for (fs::recursive_directory_iterator it(root / "source", ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file(ec))
            continue;
        const std::string text = readText(it->path());
        for (const AssetRename &r : renames)
            if (text.find("\"" + r.from + "\"") != std::string::npos)
            {
                out.push_back(fromPath(fs::relative(it->path(), root, ec)) + " quotes \"" + r.from + "\"");
                break;
            }
    }
    return out;
}
