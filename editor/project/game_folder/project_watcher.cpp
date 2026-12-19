#include "editor/project/game_folder/project_watcher.h"

namespace fs = std::filesystem;

namespace {

constexpr auto SCAN_EVERY = std::chrono::seconds(1);
const char *const ASSET_FOLDERS[] = {"art", "maps", "fonts", "sounds", "models", "materials"};

fs::path toPath(const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::string fromPath(const fs::path &p)
{
    const std::u8string u8 = p.generic_u8string();
    return std::string(u8.begin(), u8.end());
}

bool endsWith(const std::string &s, const std::string &end)
{
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

} // namespace

void ProjectWatcher::watch(const std::string &projectFolder)
{
    folder_ = projectFolder;
    stamps_ = folder_.empty() ? Stamps{} : read();
}

void ProjectWatcher::markSeen(const std::vector<std::string> &paths)
{
    std::error_code ec;
    for (const std::string &path : paths)
    {
        const fs::path p = toPath(path);
        if (fs::is_regular_file(p, ec))
            stamps_[fromPath(p)] = fs::last_write_time(p, ec);
        else
            stamps_.erase(fromPath(p));
    }
}

ProjectWatcher::Stamps ProjectWatcher::read() const
{
    Stamps now;
    std::error_code ec;
    const fs::path root = toPath(folder_);
    for (fs::directory_iterator it(root / "scenes", ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && endsWith(fromPath(it->path()), ".scene.json"))
            now[fromPath(it->path())] = it->last_write_time(ec);
    for (const char *folder : ASSET_FOLDERS)
        for (fs::recursive_directory_iterator it(root / folder, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec))
                now[fromPath(it->path())] = it->last_write_time(ec);
    for (const char *file : {"project.json", "strings.csv"})
        if (const fs::path p = root / file; fs::exists(p, ec))
            now[fromPath(p)] = fs::last_write_time(p, ec);
    return now;
}

ProjectChanges ProjectWatcher::poll()
{
    const auto now = std::chrono::steady_clock::now();
    if (folder_.empty() || now - lastScan_ < SCAN_EVERY)
        return {};
    lastScan_ = now;
    return scan();
}

ProjectChanges ProjectWatcher::scan()
{
    ProjectChanges changes;
    if (folder_.empty())
        return changes;
    Stamps now = read();
    auto note = [&](const std::string &path) {
        if (endsWith(path, ".scene.json"))
            changes.scenes.push_back(path);
        else if (endsWith(path, "/project.json"))
            changes.settings = true;
        else if (endsWith(path, "/strings.csv"))
            changes.strings = true;
        else
            changes.assets = true;
    };
    for (const auto &[path, time] : now)
        if (auto old = stamps_.find(path); old == stamps_.end() || old->second != time)
            note(path); // changed or added
    for (const auto &[path, time] : stamps_)
        if (!now.count(path))
            note(path); // removed
    stamps_ = std::move(now);
    return changes;
}
