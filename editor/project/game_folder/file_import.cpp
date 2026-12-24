#include "editor/project/game_folder/file_import.h"

#include "third_party/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;
using json = nlohmann::json;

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

fs::path toPath(const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::string fromPath(const fs::path &p)
{
    const std::u8string u8 = p.generic_u8string();
    return std::string(u8.begin(), u8.end());
}

std::string joinPath(const std::string &folder, const std::string &name)
{
    return folder.empty() ? name : folder + "/" + name;
}

// The name's extension, two parts for the build's double ones (".scene.json").
std::string fullExtension(const std::string &lowerName)
{
    for (const char *two : {".scene.json", ".font.json"})
        if (endsWith(lowerName, two) && lowerName.size() > std::string(two).size())
            return two;
    const size_t dot = lowerName.rfind('.');
    return dot == std::string::npos || dot == 0 ? "" : lowerName.substr(dot);
}

// Letters, digits and '_' only; spaces, dashes and dots become '_', no '_' twice in a row.
std::string safeStem(const std::string &stem)
{
    std::string out;
    for (unsigned char c : lower(stem))
    {
        if (std::isalnum(c))
            out += char(c);
        else if ((c == ' ' || c == '-' || c == '_' || c == '.') && !out.empty() && out.back() != '_')
            out += '_';
    }
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    return out;
}

// The kind's home folder, "" for none.
std::string homeFolder(ProjectFileKind kind)
{
    switch (kind)
    {
    case ProjectFileKind::Art: return "art";
    case ProjectFileKind::Sound: return "sounds";
    case ProjectFileKind::Music: return "sounds/music";
    case ProjectFileKind::Map:
    case ProjectFileKind::TileSet: return "maps";
    case ProjectFileKind::Model: return "models";
    case ProjectFileKind::Font: return "fonts";
    case ProjectFileKind::Scene: return "scenes";
    case ProjectFileKind::Script: return "source";
    case ProjectFileKind::Story: return "dialogue";
    default: return "";
    }
}

// Whether the build reads subfolders of the kind's home.
bool homeHasSubfolders(ProjectFileKind kind)
{
    return kind != ProjectFileKind::Scene && kind != ProjectFileKind::Font;
}

// files/ and the folders in it: packed into the ROM as they are, so a file dropped there keeps its name
// and any format will do.
bool isPackedFolder(const std::string &folder) { return folder == "files" || folder.rfind("files/", 0) == 0; }

// Formats the build can't read, and what to do instead; "" for any other.
std::string refusal(const std::string &lowerName)
{
    const std::string ext = fullExtension(lowerName);
    if (ext == ".tmx" || ext == ".tsx")
        return "the build reads Tiled's JSON formats: in Tiled, File > Export As .tmj (a tile set: .tsj)";
    if (ext == ".mp3" || ext == ".flac" || ext == ".aiff" || ext == ".m4a")
        return "sound effects are .wav or .ogg: convert it (Audacity: File > Export)";
    if (ext == ".jpg" || ext == ".jpeg" || ext == ".gif" || ext == ".bmp" || ext == ".psd")
        return "art is .png, .aseprite or .ase: save it as one of those";
    if (lowerName == "project.json" || lowerName == "input.json")
        return "the project has its own " + lowerName + ": edit that one";
    return "";
}

bool sameContents(const fs::path &a, const fs::path &b)
{
    std::error_code ec;
    if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec)
        return false;
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    return std::equal(std::istreambuf_iterator<char>(fa), std::istreambuf_iterator<char>(),
                      std::istreambuf_iterator<char>(fb), std::istreambuf_iterator<char>());
}

bool isUnder(const fs::path &path, const fs::path &folder)
{
    std::error_code ec;
    const fs::path rel = fs::relative(fs::weakly_canonical(path, ec), fs::weakly_canonical(folder, ec), ec);
    return !ec && !rel.empty() && *rel.begin() != "..";
}

// The files a dropped file refers to, as written in it (relative to its folder).
std::vector<std::string> references(const fs::path &file, const std::string &lowerName)
{
    std::vector<std::string> refs;
    const std::string ext = fullExtension(lowerName);
    if (ext != ".tmj" && ext != ".tsj" && ext != ".font.json" && ext != ".gltf")
        return refs;
    std::ifstream in(file, std::ios::binary);
    const json j = json::parse(in, nullptr, /*allow_exceptions=*/false);
    if (!j.is_object())
        return refs;
    auto add = [&](const json &o, const char *key) {
        if (o.is_object() && o.contains(key) && o[key].is_string())
            refs.push_back(o[key].get<std::string>());
    };
    if (ext == ".tmj" && j.contains("tilesets") && j["tilesets"].is_array())
        for (const json &t : j["tilesets"])
        {
            add(t, "source"); // a tile set in its own file
            add(t, "image");  // a tile set inside the map
        }
    if (ext == ".tsj")
        add(j, "image");
    if (ext == ".font.json")
        add(j, "source");
    if (ext == ".gltf")
        // A .gltf's buffers (.bin) and images, unless they are inside it (data: URIs). URIs escape
        // characters as %XX ("my%20tex.png").
        for (const char *list : {"buffers", "images"})
            if (j.contains(list) && j[list].is_array())
                for (const json &item : j[list])
                    if (item.is_object() && item.contains("uri") && item["uri"].is_string())
                    {
                        const std::string uri = item["uri"].get<std::string>();
                        if (uri.rfind("data:", 0) == 0)
                            continue;
                        std::string path;
                        for (size_t i = 0; i < uri.size(); i++)
                            if (uri[i] == '%' && i + 2 < uri.size() && std::isxdigit(uint8_t(uri[i + 1])) &&
                                std::isxdigit(uint8_t(uri[i + 2])))
                            {
                                path += char(std::stoi(uri.substr(i + 1, 2), nullptr, 16));
                                i += 2;
                            }
                            else
                                path += uri[i];
                        refs.push_back(path);
                    }
    return refs;
}

class Importer
{
public:
    Importer(const std::string &projectFolder, FileImportResult &result) : root_(toPath(projectFolder)), result_(result) {}

    // A file from outside, into `subfolder` of where its kind goes.
    void importFile(const fs::path &source, const std::string &subfolder, const std::string &dropFolder)
    {
        const std::string original = fromPath(source.filename());
        const std::string lowerName = lower(original);
        const bool packed = isPackedFolder(dropFolder);
        if (const std::string why = packed ? "" : refusal(lowerName); !why.empty())
        {
            result_.errors.push_back(original + " not imported: " + why);
            return;
        }
        std::string name = packed ? original : importFileName(original);
        if (name.empty() || name[0] == '.')
        {
            result_.errors.push_back(original + " not imported: no letters or digits in its name");
            return;
        }
        const ProjectFileKind kind = packed ? ProjectFileKind::Packed : projectFileKind(name);
        std::string folder = importFolder(kind, dropFolder);
        if (!subfolder.empty() && (homeFolder(kind).empty() || homeHasSubfolders(kind)))
            folder = joinPath(folder, subfolder);

        const std::string ext = name.substr(name.size() - fullExtension(lower(name)).size());
        const std::string stem = name.substr(0, name.size() - ext.size());
        std::string path = joinPath(folder, name);
        for (int n = 2; fs::exists(root_ / toPath(path)) || taken_.count(lower(path)); ++n)
        {
            if (sameContents(source, root_ / toPath(path)))
            {
                if (!taken_.count(lower(path))) // else another file of this drop brought it
                    result_.notes.push_back(original + " is already in the project, as " + path);
                return;
            }
            path = joinPath(folder, stem + "_" + std::to_string(n) + ext);
        }
        if (!copy(source, path))
            return;
        result_.copied.push_back(path);
        if (fromPath(toPath(path).filename()) != original)
            result_.notes.push_back(original + " imported as " + path);
        if (!packed)
            for (const std::string &ref : references(source, lowerName))
                bringAlong(source, ref, folder, original);
    }

    // A folder from outside: its files, each by its kind, under a subfolder of its name.
    void importFolderTree(const fs::path &source, const std::string &dropFolder)
    {
        const bool packed = isPackedFolder(dropFolder);
        auto folderName = [&](const fs::path &p) { return packed ? fromPath(p) : safeStem(fromPath(p)); };
        const std::string top = folderName(source.filename());
        std::error_code ec;
        std::vector<fs::path> files;
        for (fs::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && fromPath(it->path().filename())[0] != '.')
                files.push_back(it->path());
        std::sort(files.begin(), files.end()); // a map before nothing in particular, but always the same order
        for (const fs::path &file : files)
        {
            std::string subfolder = top;
            for (const fs::path &part : fs::relative(file.parent_path(), source, ec))
                if (part != ".")
                    subfolder = joinPath(subfolder, folderName(part));
            importFile(file, subfolder, dropFolder);
        }
    }

private:
    bool copy(const fs::path &source, const std::string &path)
    {
        std::error_code ec;
        const fs::path target = root_ / toPath(path);
        fs::create_directories(target.parent_path(), ec);
        if (!ec)
            fs::copy_file(source, target, fs::copy_options::none, ec);
        if (ec)
        {
            result_.errors.push_back("couldn't copy " + fromPath(source) + " to " + path + ": " + ec.message());
            return false;
        }
        taken_.insert(lower(path));
        return true;
    }

    // `ref`, which `from` refers to, next to the copy in `folder`, under its own name.
    void bringAlong(const fs::path &from, const std::string &ref, const std::string &folder, const std::string &fromName)
    {
        const fs::path relative = toPath(ref).lexically_normal();
        if (relative.is_absolute() || relative.empty() || *relative.begin() == "..")
        {
            result_.notes.push_back(fromName + " refers to " + ref + ", outside its folder: copy that into the project "
                                    "and fix the path (in Tiled for a map)");
            return;
        }
        const fs::path source = from.parent_path() / relative;
        const std::string path = joinPath(folder, fromPath(relative));
        if (!fs::exists(source))
        {
            result_.notes.push_back(fromName + " refers to " + ref + ", which isn't there");
            return;
        }
        if (taken_.count(lower(path)))
            return; // brought by another file of this drop
        if (fs::exists(root_ / toPath(path)))
        {
            if (!sameContents(source, root_ / toPath(path)))
                result_.notes.push_back(path + " is already in the project and differs from the one " + fromName +
                                        " refers to: kept the project's");
            return;
        }
        if (copy(source, path))
            for (const std::string &next : references(source, lower(fromPath(relative.filename()))))
                bringAlong(source, next, fromPath(toPath(path).parent_path()), fromPath(relative.filename()));
    }

    fs::path root_;
    FileImportResult &result_;
    std::set<std::string> taken_; // project paths written by this drop, lower case
};

} // namespace

std::string importFileName(const std::string &name)
{
    const std::string ext = fullExtension(lower(name));
    std::string stem = safeStem(name.substr(0, name.size() - ext.size()));
    const ProjectFileKind kind = projectFileKind("x" + ext);
    if ((kind == ProjectFileKind::Scene || kind == ProjectFileKind::Map || kind == ProjectFileKind::Model) &&
        !stem.empty() &&
        std::isdigit(static_cast<unsigned char>(stem[0])))
        stem = "_" + stem;
    return stem.empty() ? "" : stem + ext;
}

std::string importFolder(ProjectFileKind kind, const std::string &dropFolder)
{
    const std::string home = homeFolder(kind);
    if (home.empty())
        return dropFolder;
    const bool inHome = dropFolder == home || (homeHasSubfolders(kind) && dropFolder.rfind(home + "/", 0) == 0);
    // Music dropped anywhere under sounds/ stays where it was dropped (sounds/ is its home too).
    const bool musicInSounds = kind == ProjectFileKind::Music && (dropFolder == "sounds" || dropFolder.rfind("sounds/", 0) == 0);
    return inHome || musicInSounds ? dropFolder : home;
}

FileImportResult importFiles(const std::string &projectFolder, const std::vector<std::string> &sources,
                             const std::string &dropFolder)
{
    FileImportResult result;
    Importer importer(projectFolder, result);
    for (const std::string &s : sources)
    {
        const fs::path source = toPath(s);
        std::error_code ec;
        if (isUnder(source, toPath(projectFolder)))
            result.errors.push_back(fromPath(source.filename()) + " is already in the project: move it in the "
                                                                   "file manager");
        else if (fs::is_directory(source, ec))
            importer.importFolderTree(source, dropFolder);
        else if (fs::is_regular_file(source, ec))
            importer.importFile(source, "", dropFolder);
        else
            result.errors.push_back(s + " not imported: not a file or a folder");
    }
    return result;
}
