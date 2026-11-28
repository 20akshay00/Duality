#include "editor/app/editor_settings.h"

#include "editor/document/utf8_path.h"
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
    if (doc.is_object() && doc.contains("recentProjects") && doc["recentProjects"].is_array())
        for (const nlohmann::json &p : doc["recentProjects"])
            if (p.is_string() && int(recent_.size()) < MAX_RECENT)
                recent_.push_back(p);
    if (doc.is_object() && doc.contains("codeEditor") && doc["codeEditor"].is_string())
        codeEditor_ = doc["codeEditor"];
    if (doc.is_object() && doc.contains("emulator") && doc["emulator"].is_string())
        emulator_ = doc["emulator"];
    if (doc.is_object() && doc.contains("playOnDs") && doc["playOnDs"].is_boolean())
        playOnDs_ = doc["playOnDs"];
    if (doc.is_object() && doc.contains("playOptions") && doc["playOptions"].is_object())
    {
        const nlohmann::json &o = doc["playOptions"];
        playOptions_.shapes = o.value("shapes", false);
        playOptions_.paused = o.value("paused", false);
        playOptions_.monitor = o.value("monitor", false);
        playOptions_.muted = o.value("muted", false);
        playOptions_.scale = std::clamp(o.value("scale", 0), 0, 4);
    }
    if (doc.is_object() && doc.contains("uiScale") && doc["uiScale"].is_number())
        uiScale_ = std::clamp(doc["uiScale"].get<float>(), 0.75f, 3.0f);
    if (doc.is_object() && doc.contains("layoutScale") && doc["layoutScale"].is_number())
        layoutScale_ = doc["layoutScale"].get<float>();
    if (doc.is_object() && doc.contains("layoutVersion") && doc["layoutVersion"].is_number_integer())
        layoutVersion_ = doc["layoutVersion"].get<int>();
}

void EditorSettings::save() const
{
    if (folder_.empty())
        return;
    nlohmann::json doc;
    doc["recentProjects"] = recent_;
    if (!codeEditor_.empty())
        doc["codeEditor"] = codeEditor_;
    if (!emulator_.empty())
        doc["emulator"] = emulator_;
    doc["playOnDs"] = playOnDs_;
    doc["playOptions"] = {{"shapes", playOptions_.shapes},
                          {"paused", playOptions_.paused},
                          {"monitor", playOptions_.monitor},
                          {"muted", playOptions_.muted},
                          {"scale", playOptions_.scale}};
    doc["uiScale"] = uiScale_;
    doc["layoutScale"] = layoutScale_;
    doc["layoutVersion"] = layoutVersion_;
    std::ofstream(utf8Path(folder_ + "settings.json"), std::ios::binary) << doc.dump(2) << "\n";
}

void EditorSettings::addRecentProject(const std::string &folder)
{
    removeRecentProject(folder);
    recent_.insert(recent_.begin(), folder);
    if (int(recent_.size()) > MAX_RECENT)
        recent_.resize(MAX_RECENT);
}

void EditorSettings::removeRecentProject(const std::string &folder)
{
    recent_.erase(std::remove(recent_.begin(), recent_.end(), folder), recent_.end());
}
