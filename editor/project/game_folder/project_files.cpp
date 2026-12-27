#include "editor/project/game_folder/project_files.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

bool endsWith(const std::string &s, const std::string &end)
{
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

bool startsWith(const std::string &s, const std::string &start) { return s.rfind(start, 0) == 0; }

std::string extension(const std::string &path)
{
    const size_t slash = path.rfind('/');
    const size_t dot = path.rfind('.');
    return dot == std::string::npos || (slash != std::string::npos && dot < slash) ? "" : lower(path.substr(dot));
}

// `path` under `folder` ("art/"), without `suffix` (".png"); "" if it isn't under it.
std::string under(const std::string &path, const std::string &folder, const std::string &suffix)
{
    if (!startsWith(path, folder) || path.size() <= folder.size() + suffix.size())
        return "";
    return path.substr(folder.size(), path.size() - folder.size() - suffix.size());
}

bool leftOut(const std::string &name, bool isFolder, bool atRoot)
{
    if (name.empty() || name[0] == '.')
        return true;
    if (isFolder)
        return atRoot && name == "build";
    const std::string ext = extension(name);
    return ext == ".nds" || ext == ".elf" || ext == ".sav" || ext == ".dsv";
}

void scanFolder(const std::filesystem::path &dir, const std::string &relative, ProjectFileEntry &into)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<ProjectFileEntry> folders, files;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const std::u8string u8 = it->path().filename().u8string();
        const std::string name(u8.begin(), u8.end());
        const bool isFolder = it->is_directory(ec);
        if (leftOut(name, isFolder, relative.empty()))
            continue;
        ProjectFileEntry e;
        e.name = name;
        e.path = relative.empty() ? name : relative + "/" + name;
        if (isFolder)
        {
            e.kind = ProjectFileKind::Folder;
            scanFolder(it->path(), e.path, e);
            folders.push_back(std::move(e));
        }
        else if (it->is_regular_file(ec))
        {
            e.kind = projectFileKind(e.path);
            e.assetName = projectAssetName(e.path, e.kind);
            files.push_back(std::move(e));
        }
    }
    auto byName = [](const ProjectFileEntry &a, const ProjectFileEntry &b) { return lower(a.name) < lower(b.name); };
    std::sort(folders.begin(), folders.end(), byName);
    std::sort(files.begin(), files.end(), byName);
    into.children = std::move(folders);
    into.children.insert(into.children.end(), std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
}

} // namespace

ProjectFileKind projectFileKind(const std::string &path)
{
    const std::string name = lower(path.substr(path.rfind('/') + 1));
    const std::string ext = extension(path);
    if (startsWith(path, "files/"))
        return ProjectFileKind::Packed;
    if (endsWith(name, ".scene.json"))
        return ProjectFileKind::Scene;
    if (endsWith(name, ".font.json") || ext == ".bdf")
        return ProjectFileKind::Font;
    if (endsWith(name, ".sfx.json")) // a chip sound: an effect (duality/asset_pipeline/sound/chip_sound_file.h)
        return ProjectFileKind::Sound;
    if (endsWith(name, ".material.json"))
        return ProjectFileKind::Material;
    if (path == "project.json")
        return ProjectFileKind::Project;
    if (path == "input.json")
        return ProjectFileKind::Input;
    if (ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".cc")
        return ProjectFileKind::Script;
    if (ext == ".aseprite" || ext == ".ase" || ext == ".png")
        return ProjectFileKind::Art;
    if (ext == ".tmj")
        return ProjectFileKind::Map;
    if (ext == ".tsj")
        return ProjectFileKind::TileSet;
    if (ext == ".glb" || ext == ".gltf")
        return ProjectFileKind::Model;
    if (ext == ".wav" || ext == ".ogg" || ext == ".mp3")
        return ProjectFileKind::Sound;
    if (ext == ".xm" || ext == ".it" || ext == ".s3m" || ext == ".mod")
        return ProjectFileKind::Music;
    if (ext == ".json" || ext == ".md" || ext == ".txt")
        return ProjectFileKind::Text;
    if (ext == ".ink")
        return ProjectFileKind::Story;
    return ProjectFileKind::Other;
}

std::string projectAssetName(const std::string &path, ProjectFileKind kind)
{
    const std::string ext = extension(path);
    switch (kind)
    {
    case ProjectFileKind::Art: return under(path, "art/", ext);
    case ProjectFileKind::Map: return under(path, "maps/", ext);
    case ProjectFileKind::Model:
    {
        // models/NAME.glb names the model's scene; one in a subfolder gives meshes but no scene.
        const std::string name = under(path, "models/", ext);
        return name.find('/') == std::string::npos ? name : "";
    }
    case ProjectFileKind::Sound:
        return under(path, "sounds/", endsWith(lower(path), ".sfx.json") ? ".sfx.json" : ext);
    case ProjectFileKind::Music: return under(path, "sounds/", ext);
    case ProjectFileKind::Scene:
    {
        // scenes/NAME.scene.json, directly in scenes/ (the build reads no subfolders).
        const std::string name = under(path, "scenes/", ".scene.json");
        return name.find('/') == std::string::npos ? name : "";
    }
    case ProjectFileKind::Font:
    {
        const std::string name = under(path, "fonts/", ".font.json");
        return endsWith(lower(path), ".font.json") && name.find('/') == std::string::npos ? name : "";
    }
    case ProjectFileKind::Material: return under(path, "materials/", ".material.json"); // "sky/Sky": a model's
    case ProjectFileKind::Story:
    {
        // dialogue/NAME.ink, directly in dialogue/ (files in subfolders are parts, duality.mk).
        const std::string name = under(path, "dialogue/", ".ink");
        return name.find('/') == std::string::npos ? name : "";
    }
    default: return "";
    }
}

ProjectFileEntry scanProjectFiles(const std::string &folder)
{
    ProjectFileEntry root;
    root.kind = ProjectFileKind::Folder;
    const std::u8string u8(folder.begin(), folder.end());
    scanFolder(std::filesystem::path(u8), "", root);
    return root;
}

bool projectFileMatches(const ProjectFileEntry &entry, const std::string &filter)
{
    if (filter.empty() || lower(entry.name).find(lower(filter)) != std::string::npos)
        return true;
    for (const ProjectFileEntry &child : entry.children)
        if (projectFileMatches(child, filter))
            return true;
    return false;
}
