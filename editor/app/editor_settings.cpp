#include "editor/app/editor_settings.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "third_party/nlohmann/json.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <fstream>
#include <sstream>

void EditorSettings::load()
{
    if (char *path = SDL_GetPrefPath("duality", "editor"))
    {
        folder_ = path;
        SDL_free(path);
    }
    if (folder_.empty())
        return;
    std::ifstream in(utf8Path(folder_ + "settings.json"), std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    const nlohmann::json doc = nlohmann::json::parse(text.str(), nullptr, false);
    if (doc.is_object() && doc.contains("projects") && doc["projects"].is_array())
    {
        for (const nlohmann::json &p : doc["projects"])
            if (p.is_object() && p.value("folder", std::string()) != "")
            {
                KnownProject k{normalProjectFolder(p.value("folder", std::string())),
                               p.value("lastOpened", int64_t(0)), p.value("favourite", false), {}};
                if (p.contains("tags") && p["tags"].is_array())
                    for (const nlohmann::json &t : p["tags"])
                        if (t.is_string())
                            k.tags.push_back(t);
                projects_.push_back(k);
            }
    }
    else if (doc.is_object() && doc.contains("recentProjects") && doc["recentProjects"].is_array())
    {
        // Settings from before the project list: the recent projects, most recent first. Their times
        // are unknown; 0 for all keeps this order (the list's sort is stable).
        for (const nlohmann::json &p : doc["recentProjects"])
            if (p.is_string())
                projects_.push_back({normalProjectFolder(p), 0, false, {}});
    }
    for (const char *key : {"scanFolders", "removedProjects"})
        if (doc.is_object() && doc.contains(key) && doc[key].is_array())
            for (const nlohmann::json &p : doc[key])
                if (p.is_string())
                    (key[0] == 's' ? scanFolders_ : removedProjects_).push_back(normalProjectFolder(p));
    if (doc.is_object() && doc.contains("startInProjectList") && doc["startInProjectList"].is_boolean())
        startInProjectList_ = doc["startInProjectList"];
    if (doc.is_object() && doc.contains("codeEditor") && doc["codeEditor"].is_string())
        codeEditor_ = doc["codeEditor"];
    if (doc.is_object() && doc.contains("emulators") && doc["emulators"].is_array())
    {
        for (const nlohmann::json &e : doc["emulators"])
            if (e.is_object() && e.value("name", std::string()) != "")
                emulators_.push_back({e.value("name", std::string()), e.value("path", std::string()),
                                      e.value("arguments", std::string())});
    }
    else
    {
        // No list yet: melonDS and DeSmuME, with the single paths settings kept before the list.
        const auto old = [&](const char *key) {
            return doc.is_object() && doc.contains(key) && doc[key].is_string() ? doc[key].get<std::string>() : "";
        };
        emulators_ = {{"melonDS", old("emulator"), ""}, {"DeSmuME", old("desmume"), ""}};
        needsDefaultEmulatorPaths_ = true;
    }
    if (doc.is_object() && doc.contains("toolchain") && doc["toolchain"].is_object())
    {
        const nlohmann::json &t = doc["toolchain"];
        for (auto [key, field] : {std::pair{"msys2", &toolchain_.msys2}, std::pair{"wonderful", &toolchain_.wonderful},
                                  std::pair{"blocksds", &toolchain_.blocksds}})
            if (t.contains(key) && t[key].is_string())
                *field = t[key];
    }
    if (doc.is_object() && doc.contains("playEmulator") && doc["playEmulator"].is_string())
        playEmulator_ = doc["playEmulator"];
    // "playTarget"; settings from before the DSi target kept a yes/no, "playOnDs".
    if (doc.is_object() && doc.contains("playOnDs") && doc["playOnDs"].is_boolean())
        playTarget_ = doc["playOnDs"].get<bool>() ? PlayTarget::Emulator : PlayTarget::PcHost;
    if (doc.is_object() && doc.contains("playTarget") && doc["playTarget"].is_string())
    {
        const std::string t = doc["playTarget"];
        playTarget_ = t == "dsi" ? PlayTarget::DsiWifi : t == "emulator" ? PlayTarget::Emulator : PlayTarget::PcHost;
    }
    if (doc.is_object() && doc.contains("dsiByProject") && doc["dsiByProject"].is_object())
        for (auto p = doc["dsiByProject"].begin(); p != doc["dsiByProject"].end(); ++p)
            if (p.value().is_string())
                dsiByProject_[p.key()] = p.value().get<std::string>();
    if (doc.is_object() && doc.contains("previewLanguage") && doc["previewLanguage"].is_object())
        for (auto p = doc["previewLanguage"].begin(); p != doc["previewLanguage"].end(); ++p)
            if (p.value().is_string())
                languageByProject_[p.key()] = p.value().get<std::string>();
    if (doc.is_object() && doc.contains("playOptions") && doc["playOptions"].is_object())
    {
        const nlohmann::json &o = doc["playOptions"];
        playOptions_.shapes = o.value("shapes", false);
        playOptions_.paused = o.value("paused", false);
        playOptions_.monitor = o.value("monitor", false);
        playOptions_.muted = o.value("muted", false);
        playOptions_.restartOnSave = o.value("restartOnSave", false);
        playOptions_.twoPlayers = o.value("twoPlayers", false);
        playOptions_.scale = std::clamp(o.value("scale", 0), 0, 4);
    }
    if (doc.is_object() && doc.contains("uiScale") && doc["uiScale"].is_number())
        uiScale_ = std::clamp(doc["uiScale"].get<float>(), 0.75f, 3.0f);
    if (doc.is_object() && doc.contains("layoutScale") && doc["layoutScale"].is_number())
        layoutScale_ = doc["layoutScale"].get<float>();
    if (doc.is_object() && doc.contains("layoutVersion") && doc["layoutVersion"].is_number_integer())
        layoutVersion_ = doc["layoutVersion"].get<int>();
    if (doc.is_object() && doc.contains("alongside") && doc["alongside"].is_object())
        for (auto p = doc["alongside"].begin(); p != doc["alongside"].end(); ++p)
            if (p.value().is_object())
                for (auto s = p.value().begin(); s != p.value().end(); ++s)
                    if (s.value().is_string())
                        alongside_[p.key()][s.key()] = s.value().get<std::string>();
}

std::string EditorSettings::alongsideScene(const std::string &project, const std::string &scene) const
{
    const auto p = alongside_.find(project);
    if (p == alongside_.end())
        return "";
    const auto s = p->second.find(scene);
    return s == p->second.end() ? "" : s->second;
}

void EditorSettings::setAlongsideScene(const std::string &project, const std::string &scene, const std::string &other)
{
    if (other.empty())
        alongside_[project].erase(scene);
    else
        alongside_[project][scene] = other;
}

std::string EditorSettings::previewLanguage(const std::string &project) const
{
    const auto p = languageByProject_.find(project);
    return p == languageByProject_.end() ? "" : p->second;
}

std::string EditorSettings::dsiMac(const std::string &project) const
{
    const auto p = dsiByProject_.find(project);
    return p == dsiByProject_.end() ? "" : p->second;
}

void EditorSettings::save() const
{
    if (folder_.empty())
        return;
    nlohmann::json doc;
    doc["projects"] = nlohmann::json::array();
    for (const KnownProject &k : projects_)
    {
        nlohmann::json entry = {{"folder", k.folder}, {"lastOpened", k.lastOpened}};
        if (k.favourite)
            entry["favourite"] = true;
        if (!k.tags.empty())
            entry["tags"] = k.tags;
        doc["projects"].push_back(entry);
    }
    doc["scanFolders"] = scanFolders_;
    doc["removedProjects"] = removedProjects_;
    doc["startInProjectList"] = startInProjectList_;
    if (!codeEditor_.empty())
        doc["codeEditor"] = codeEditor_;
    doc["emulators"] = nlohmann::json::array();
    for (const EmulatorEntry &e : emulators_)
    {
        nlohmann::json entry = {{"name", e.name}, {"path", e.path}};
        if (!e.arguments.empty())
            entry["arguments"] = e.arguments;
        doc["emulators"].push_back(entry);
    }
    if (!playEmulator_.empty())
        doc["playEmulator"] = playEmulator_;
    if (!toolchain_.empty())
        doc["toolchain"] = {{"msys2", toolchain_.msys2}, {"wonderful", toolchain_.wonderful}, {"blocksds", toolchain_.blocksds}};
    doc["playTarget"] = playTarget_ == PlayTarget::DsiWifi   ? "dsi"
                        : playTarget_ == PlayTarget::Emulator ? "emulator"
                                                             : "pc";
    if (!dsiByProject_.empty())
        doc["dsiByProject"] = dsiByProject_;
    if (!languageByProject_.empty())
        doc["previewLanguage"] = languageByProject_;
    doc["playOptions"] = {{"shapes", playOptions_.shapes},
                          {"paused", playOptions_.paused},
                          {"monitor", playOptions_.monitor},
                          {"muted", playOptions_.muted},
                          {"restartOnSave", playOptions_.restartOnSave},
                          {"twoPlayers", playOptions_.twoPlayers},
                          {"scale", playOptions_.scale}};
    doc["uiScale"] = uiScale_;
    doc["layoutScale"] = layoutScale_;
    doc["layoutVersion"] = layoutVersion_;
    if (!alongside_.empty())
        doc["alongside"] = alongside_;
    std::ofstream(utf8Path(folder_ + "settings.json"), std::ios::binary) << doc.dump(2) << "\n";
}

void EditorSettings::projectOpened(const std::string &folder, int64_t now)
{
    const std::string f = normalProjectFolder(folder);
    removedProjects_.erase(std::remove(removedProjects_.begin(), removedProjects_.end(), f), removedProjects_.end());
    for (KnownProject &k : projects_)
        if (k.folder == f)
        {
            k.lastOpened = now;
            return;
        }
    projects_.push_back({f, now, false, {}});
}

void EditorSettings::removeProject(const std::string &folder)
{
    const std::string f = normalProjectFolder(folder);
    std::erase_if(projects_, [&](const KnownProject &k) { return k.folder == f; });
    if (std::find(removedProjects_.begin(), removedProjects_.end(), f) == removedProjects_.end())
        removedProjects_.push_back(f);
}

std::string EditorSettings::lastProject() const
{
    // The first of the latest: migrated records (all 0) keep their recent-first order.
    const KnownProject *last = nullptr;
    for (const KnownProject &k : projects_)
        if (!last || k.lastOpened > last->lastOpened)
            last = &k;
    return last ? last->folder : "";
}
