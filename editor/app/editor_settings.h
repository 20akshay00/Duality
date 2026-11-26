// EditorSettings: what the editor remembers per user (not per game): recent
// projects, the code editor's command. Kept in the OS's folder for an application's settings
// (SDL_GetPrefPath: %APPDATA%\duality\editor on Windows, ~/.local/share/... on
// Linux, ~/Library/Application Support/... on macOS), with the panel layout
// (ImGui's layout.ini) beside it.

#pragma once

#include <string>
#include <vector>

class EditorSettings
{
public:
    static constexpr int MAX_RECENT = 8;

    void load(); // missing or broken settings: the defaults
    void save() const;

    const std::string &folder() const { return folder_; } // ends in a separator; "" if SDL has none
    std::string layoutPath() const { return folder_.empty() ? "" : folder_ + "layout.ini"; }

    const std::vector<std::string> &recentProjects() const { return recent_; }
    void addRecentProject(const std::string &folder); // to the front; at most MAX_RECENT
    void removeRecentProject(const std::string &folder);

    // The line that opens a file at a line (code_editor.h); "" for the default.
    const std::string &codeEditorCommand() const { return codeEditor_; }
    void setCodeEditorCommand(const std::string &command) { codeEditor_ = command; }

private:
    std::string folder_;
    std::vector<std::string> recent_;
    std::string codeEditor_;
};
