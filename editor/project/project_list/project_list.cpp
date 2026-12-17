#include "editor/project/project_list/project_list.h"

#include "duality/asset_pipeline/project/project_file.h"
#include "duality/asset_pipeline/project/utf8_path.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::string readText(const fs::path &path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// project.json read as a duality project's settings; false if missing or not one.
bool readSettings(const std::string &folder, ProjectFile &out)
{
    std::error_code ec;
    const fs::path file = utf8Path(folder) / "project.json";
    if (!fs::is_regular_file(file, ec))
        return false;
    std::vector<std::string> errors;
    return readProjectFile(readText(file), out, errors);
}

std::string lower(std::string s)
{
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string lastPart(const std::string &folder)
{
    const size_t slash = folder.rfind('/');
    return slash == std::string::npos ? folder : folder.substr(slash + 1);
}

} // namespace

std::string normalProjectFolder(const std::string &folder)
{
    std::string out = folder;
    std::replace(out.begin(), out.end(), '\\', '/');
    while (out.size() > 1 && out.back() == '/' && !(out.size() == 3 && out[1] == ':'))
        out.pop_back();
    if (out.size() >= 2 && out[1] == ':')
        out[0] = char(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

ProjectListRow readProjectListRow(const KnownProject &known)
{
    ProjectListRow row;
    row.known = known;
    ProjectFile settings;
    if (!readSettings(known.folder, settings))
    {
        row.missing = true;
        row.title = lastPart(known.folder);
        return row;
    }
    row.title = settings.title;
    row.console = settings.console;
    if (!settings.icon.empty())
    {
        std::error_code ec;
        const fs::path icon = utf8Path(known.folder) / utf8Path(settings.icon);
        if (fs::is_regular_file(icon, ec))
            row.iconPath = normalProjectFolder(utf8Text(icon));
    }
    return row;
}

std::vector<std::string> scanForProjects(const std::vector<std::string> &scanFolders, const std::atomic<bool> *stop)
{
    std::set<std::string> found;
    for (const std::string &top : scanFolders)
    {
        std::error_code ec;
        if (!fs::is_directory(utf8Path(top), ec))
            continue;
        std::vector<fs::path> pending{utf8Path(top)};
        while (!pending.empty())
        {
            if (stop && *stop)
                return {};
            const fs::path folder = pending.back();
            pending.pop_back();
            const std::string text = normalProjectFolder(utf8Text(folder));
            ProjectFile settings;
            if (readSettings(text, settings))
            {
                found.insert(text);
                continue; // no games inside a game
            }
            for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end; it.increment(ec))
            {
                std::error_code typeError;
                if (!it->is_directory(typeError) || it->is_symlink(typeError))
                    continue;
                const std::string name = utf8Text(it->path().filename().u8string());
                if (name == "build" || name.empty() || name[0] == '.')
                    continue;
                pending.push_back(it->path());
            }
        }
    }
    return {found.begin(), found.end()};
}

ProjectScan::~ProjectScan()
{
    stop_ = true;
    if (result_.valid())
        result_.wait();
}

void ProjectScan::start(const std::vector<std::string> &scanFolders)
{
    if (result_.valid())
        return;
    stop_ = false;
    result_ = std::async(std::launch::async, [this, scanFolders] { return scanForProjects(scanFolders, &stop_); });
}

std::optional<std::vector<std::string>> ProjectScan::poll()
{
    if (!result_.valid() || result_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return std::nullopt;
    return result_.get();
}

bool addScannedProjects(std::vector<KnownProject> &known, const std::vector<std::string> &found,
                        const std::vector<std::string> &removed)
{
    bool added = false;
    for (const std::string &folder : found)
    {
        const auto same = [&](const KnownProject &k) { return k.folder == folder; };
        if (std::find(removed.begin(), removed.end(), folder) != removed.end() ||
            std::find_if(known.begin(), known.end(), same) != known.end())
            continue;
        known.push_back({folder, 0, false, {}});
        added = true;
    }
    return added;
}

std::vector<size_t> projectListOrder(const std::vector<ProjectListRow> &rows, ProjectListSort sort,
                                     const std::string &filter, const std::string &tag)
{
    const std::string wanted = lower(filter);
    std::vector<size_t> out;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const ProjectListRow &r = rows[i];
        if (!wanted.empty() && lower(r.title).find(wanted) == std::string::npos &&
            lower(r.known.folder).find(wanted) == std::string::npos)
            continue;
        if (!tag.empty() && std::find(r.known.tags.begin(), r.known.tags.end(), tag) == r.known.tags.end())
            continue;
        out.push_back(i);
    }
    // Stable: equal keys keep the records' order (never opened ones, in the order they were added).
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) {
        const ProjectListRow &x = rows[a], &y = rows[b];
        if (x.known.favourite != y.known.favourite)
            return x.known.favourite;
        switch (sort)
        {
        case ProjectListSort::LastOpened:
            return x.known.lastOpened > y.known.lastOpened;
        case ProjectListSort::Title:
            return lower(x.title) < lower(y.title);
        case ProjectListSort::Folder:
            return lower(x.known.folder) < lower(y.known.folder);
        }
        return false;
    });
    return out;
}

std::vector<std::string> projectListTags(const std::vector<KnownProject> &known)
{
    std::set<std::string> tags;
    for (const KnownProject &k : known)
        tags.insert(k.tags.begin(), k.tags.end());
    return {tags.begin(), tags.end()};
}

std::vector<std::string> parseProjectTags(const std::string &text)
{
    std::vector<std::string> out;
    std::stringstream in(text);
    std::string part;
    while (std::getline(in, part, ','))
    {
        const size_t first = part.find_first_not_of(" \t");
        if (first == std::string::npos)
            continue;
        part = part.substr(first, part.find_last_not_of(" \t") - first + 1);
        if (std::find(out.begin(), out.end(), part) == out.end())
            out.push_back(part);
    }
    return out;
}

std::string renameProjectTitle(const std::string &folder, const std::string &title)
{
    if (title.empty())
        return "A title can't be empty.";
    const fs::path file = utf8Path(folder) / "project.json";
    ProjectFile settings;
    std::vector<std::string> errors;
    if (!readProjectFile(readText(file), settings, errors))
        return "project.json doesn't read: " + (errors.empty() ? std::string("unknown problem") : errors.front());
    settings.title = title;
    std::ofstream out(file, std::ios::binary);
    out << writeProjectFile(settings);
    return out ? "" : "can't write " + normalProjectFolder(utf8Text(file));
}

std::string duplicateProject(const std::string &folder, std::string &copyFolder)
{
    const fs::path from = utf8Path(folder);
    ProjectFile settings;
    if (!readSettings(folder, settings))
        return "not a game folder (no readable project.json): " + folder;
    std::error_code ec;
    fs::path to;
    std::string suffix;
    for (int n = 1;; ++n)
    {
        suffix = n == 1 ? "copy" : "copy" + std::to_string(n);
        to = from.parent_path() / utf8Path(utf8Text(from.filename().u8string()) + "-" + suffix);
        if (!fs::exists(to, ec))
            break;
    }
    // Everything but build/ at the top (the copy builds its own).
    if (!fs::create_directory(to, ec))
        return "can't make " + normalProjectFolder(utf8Text(to)) + (ec ? ": " + ec.message() : "");
    for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().filename() == "build")
            continue;
        fs::copy(it->path(), to / it->path().filename(), fs::copy_options::recursive, ec);
        if (ec)
            break;
    }
    if (!ec)
    {
        settings.name += "_" + suffix;
        settings.title += " (copy)";
        std::ofstream out(to / "project.json", std::ios::binary);
        out << writeProjectFile(settings);
        if (!out)
            ec = std::make_error_code(std::errc::io_error);
    }
    if (ec)
    {
        std::error_code ignored;
        fs::remove_all(to, ignored);
        return "can't copy " + folder + ": " + ec.message();
    }
    copyFolder = normalProjectFolder(utf8Text(to));
    return "";
}
