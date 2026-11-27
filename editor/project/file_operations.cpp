#include "editor/project/file_operations.h"

#include "duality/tools/scene_file.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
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

// Which asset type's properties a kind's names go in, and whether "instance" does too.
const char *propertyType(ProjectFileKind kind)
{
    switch (kind)
    {
    case ProjectFileKind::Art: return "Texture";
    case ProjectFileKind::Sound:
    case ProjectFileKind::Music: return "Sound";
    case ProjectFileKind::Font: return "Font";
    case ProjectFileKind::Scene: return "Scene";
    case ProjectFileKind::Map: return "TileMap";
    default: return "";
    }
}

// Renames in one props object; true if any changed.
bool renameProps(OrderedJson &props, const std::vector<AssetRename> &renames, const AssetProperties &properties)
{
    if (!props.is_object())
        return false;
    bool changed = false;
    for (auto it = props.begin(); it != props.end(); ++it)
    {
        if (!it.value().is_string())
            continue;
        const std::string value = it.value().get<std::string>();
        for (const AssetRename &r : renames)
        {
            const auto names = properties.find(propertyType(r.kind));
            if (names == properties.end() || !names->second.count(it.key()))
                continue;
            if (r.kind == ProjectFileKind::Map && value.rfind(r.from + "/", 0) == 0) // "level1/Front"
            {
                it.value() = r.to + value.substr(r.from.size());
                changed = true;
                break;
            }
            if (value == r.from)
            {
                it.value() = r.to;
                changed = true;
                break;
            }
        }
    }
    return changed;
}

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

std::optional<std::string> renameInScene(const std::string &sceneText, const std::vector<AssetRename> &renames,
                                         const AssetProperties &properties)
{
    SceneFile file;
    std::string error;
    if (renames.empty() || !readSceneFile(sceneText, file, error))
        return std::nullopt;
    bool changed = false;
    for (SceneFileEntry &e : file.nodes)
    {
        OrderedJson &n = e.value;
        if (!n.is_object())
            continue;
        if (n.contains("instance") && n["instance"].is_string())
            for (const AssetRename &r : renames)
                if ((r.kind == ProjectFileKind::Scene || r.kind == ProjectFileKind::Map) && n["instance"] == r.from)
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
    if (!changed)
        return std::nullopt;
    return writeSceneFile(file);
}

std::vector<std::string> renameInScenes(const std::string &projectFolder, const std::vector<AssetRename> &renames,
                                        const AssetProperties &properties)
{
    std::vector<std::string> changed;
    std::error_code ec;
    for (fs::directory_iterator it(toPath(projectFolder) / "scenes", ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string name = fromPath(it->path().filename());
        if (!it->is_regular_file(ec) || name.size() <= 11 || name.compare(name.size() - 11, 11, ".scene.json") != 0)
            continue;
        if (const std::optional<std::string> text = renameInScene(readText(it->path()), renames, properties))
        {
            std::ofstream(it->path(), std::ios::binary) << *text;
            changed.push_back(name.substr(0, name.size() - 11));
        }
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
