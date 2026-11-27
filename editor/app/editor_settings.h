// EditorSettings: what the editor remembers per user (not per game): recent
// projects, the code editor's command, the UI scale. Kept in the OS's folder for an application's settings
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

    // The editor's size on top of the display's own scale: 1.5 draws everything half as
    // large again (View > UI scale).
    float uiScale() const { return uiScale_; }
    void setUiScale(float scale) { uiScale_ = scale; }
    // The scale the panel layout (layout.ini, in pixels) was made at: another scale rebuilds it.
    float layoutScale() const { return layoutScale_; }
    void setLayoutScale(float scale) { layoutScale_ = scale; }
    // The version of the default layout the saved one was made from (EditorApp::LAYOUT_VERSION).
    int layoutVersion() const { return layoutVersion_; }
    void setLayoutVersion(int version) { layoutVersion_ = version; }

private:
    std::string folder_;
    std::vector<std::string> recent_;
    std::string codeEditor_;
    float uiScale_ = 1.25f;
    float layoutScale_ = 0;
    int layoutVersion_ = 0;
};
