#include "editor/app/editor_settings_window.h"

#include "editor/app/code_editor.h"
#include "editor/widgets/editor_checkbox.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/text_input.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <filesystem>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void errorLine(const std::string &text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::ERR));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

void hoverHelp(const char *help)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", help);
}

std::string forwardSlashes(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

} // namespace

void EditorSettingsWindow::open(const EditorSettings &settings, Tab tab)
{
    open_ = true;
    selectTab_ = tab;
    codeEditor_ = settings.codeEditorCommand();
    emulators_ = settings.emulators();
    savedNames_.clear();
    for (const EmulatorEntry &e : emulators_)
        savedNames_.push_back(e.name);
    nameProblem_.clear();
    toolchain_ = settings.toolchainPaths();
    ImGui::SetWindowFocus("Editor Settings");
}

void EditorSettingsWindow::saveEmulators(EditorSettings &settings)
{
    nameProblem_.clear();
    for (size_t i = 0; i < emulators_.size() && nameProblem_.empty(); i++)
        nameProblem_ = emulatorNameProblem(emulators_, i, emulators_[i].name);
    if (!nameProblem_.empty())
        return;
    // A renamed emulator stays the Play target if it was.
    for (size_t i = 0; i < savedNames_.size() && i < emulators_.size(); i++)
        if (savedNames_[i] == settings.playEmulator() && emulators_[i].name != savedNames_[i])
        {
            settings.setPlayEmulator(emulators_[i].name);
            break;
        }
    settings.setEmulators(emulators_);
    settings.save();
    savedNames_.clear();
    for (const EmulatorEntry &e : emulators_)
        savedNames_.push_back(e.name);
}

void EditorSettingsWindow::draw(EditorSettings &settings, SDL_Window *window, const ToolchainReport &toolchain,
                                const std::string &engineFolder)
{
    {
        std::lock_guard<std::mutex> lock(chosenMutex_);
        if (chosen_)
        {
            if (chosen_->first < emulators_.size()) // not removed while the dialog was open
            {
                emulators_[chosen_->first].path = forwardSlashes(chosen_->second);
                saveEmulators(settings);
            }
            chosen_.reset();
        }
        if (chosenFolder_ && chosenFolder_->first == SCAN_FOLDER)
        {
            std::vector<std::string> folders = settings.scanFolders();
            const std::string folder = normalProjectFolder(chosenFolder_->second);
            if (std::find(folders.begin(), folders.end(), folder) == folders.end())
            {
                folders.push_back(folder);
                settings.setScanFolders(folders);
                settings.save();
                scanFoldersChanged_ = true;
            }
            chosenFolder_.reset();
        }
        if (chosenFolder_)
        {
            std::string *fields[] = {&toolchain_.msys2, &toolchain_.wonderful, &toolchain_.blocksds};
            *fields[chosenFolder_->first] = forwardSlashes(chosenFolder_->second);
            saveToolchain(settings);
            chosenFolder_.reset();
        }
    }
    if (!open_)
        return;
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    const float font = ImGui::GetFontSize();
    ImGui::SetNextWindowSize({std::min(font * 60, vp->WorkSize.x * 0.9f), 0}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.3f},
                            ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, ImGui::GetStyle().PopupBorderSize); // floating: an edge
    const bool shown = ImGui::Begin("Editor Settings", &open_, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleVar();
    if (shown && ImGui::BeginTabBar("##tabs"))
    {
        const auto flags = [&](Tab tab) {
            return selectTab_ == tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        };
        if (ImGui::BeginTabItem("Paths", nullptr, flags(Tab::Paths)))
        {
            drawPaths(settings, window, toolchain, engineFolder);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Project list", nullptr, flags(Tab::ProjectList)))
        {
            drawProjectList(settings, window);
            ImGui::EndTabItem();
        }
        selectTab_.reset();
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void EditorSettingsWindow::drawPaths(EditorSettings &settings, SDL_Window *window, const ToolchainReport &toolchain,
                                     const std::string &engineFolder)
{
    const ImVec4 muted = colour(monitor_style::MUTED);
    ImGui::SeparatorText("Code editor");
    ImGui::SetNextItemWidth(-1);
    textInput("##codeEditor", codeEditor_, 0, CodeEditor::DEFAULT_COMMAND);
    hoverHelp("The command that opens a source file at a line: {file} and {line} are filled in.");
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        // Empty, or the default: the default (so a later change of default reaches it).
        settings.setCodeEditorCommand(codeEditor_ == CodeEditor::DEFAULT_COMMAND ? "" : codeEditor_);
        settings.save();
    }
    ImGui::TextColored(muted, "Sublime Text: subl {file}:{line}    Notepad++: notepad++ -n{line} {file}");

    ImGui::Spacing();
    ImGui::SeparatorText("Emulators");
    drawEmulators(settings, window);

    ImGui::Spacing();
    ImGui::SeparatorText("Toolchain");
    drawToolchain(settings, window, toolchain, engineFolder);
}

void EditorSettingsWindow::saveToolchain(EditorSettings &settings)
{
    settings.setToolchainPaths(toolchain_);
    settings.save();
    toolchainChanged_ = true;
}

void EditorSettingsWindow::drawToolchain(EditorSettings &settings, SDL_Window *window,
                                         const ToolchainReport &toolchain, const std::string &engineFolder)
{
    const ImVec4 muted = colour(monitor_style::MUTED);
    ImGui::TextColored(muted, "Leave a folder empty to have it found.");
    struct Field
    {
        const char *label;
        std::string *text;
        const char *help;
    };
    const Field fields[] = {
        {"MSYS2", &toolchain_.msys2, "MSYS2's folder (C:/msys64), whose make runs the build. Wonderful is in its /opt/wonderful."},
        {"ARM GCC (Wonderful)", &toolchain_.wonderful,
         "Wonderful's folder, with the DS compiler in toolchain/gcc-arm-none-eabi/bin."},
        {"BlocksDS", &toolchain_.blocksds, "BlocksDS's core folder, with libs/libnds and tools/ndstool. devkitPro's libnds is a different library."},
    };
#ifdef _WIN32
    const int first = 0;
#else
    const int first = 1; // MSYS2 is Windows' alone
#endif
    if (ImGui::BeginTable("##toolchain", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX))
    {
        ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9);
        ImGui::TableSetupColumn("##path", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##browse", ImGuiTableColumnFlags_WidthFixed);
        for (int i = first; i < 3; i++)
        {
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(fields[i].label);
            hoverHelp(fields[i].help);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            textInput("##path", *fields[i].text, 0, "found automatically");
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                *fields[i].text = forwardSlashes(*fields[i].text);
                saveToolchain(settings);
            }
            ImGui::TableNextColumn();
            if (ImGui::Button("Browse..."))
                browseFolder(i, *fields[i].text, window);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // What the search found: the toolchain builds use, and why each place before it didn't work.
    if (const ToolchainCandidate *c = toolchain.chosen())
    {
        const std::string where = c->paths.msys2.empty() ? c->paths.wonderful : c->paths.msys2;
        ImGui::Text("Builds use: %s (%s, BlocksDS %s)", where.c_str(), toolchainSourceName(c->source),
                    c->blocksdsVersion.empty() ? "version unknown" : c->blocksdsVersion.c_str());
        for (size_t i = 0; i + 1 < toolchain.tried.size(); i++)
            ImGui::TextColored(muted, "Not used: %s: %s", toolchainSourceName(toolchain.tried[i].source),
                               toolchain.tried[i].problem.c_str());
        if (const std::string warning = versionWarning(toolchain); !warning.empty())
            errorLine(warning);
    }
    else
        errorLine(noToolchainMessage(toolchain));
    if (const std::string problem = folderSpaceProblem("duality", engineFolder); !problem.empty())
        errorLine(problem);
    if (ImGui::Button("Check again"))
        toolchainChanged_ = true;
    hoverHelp("Look for the toolchain again, after installing or moving one.");
}

void EditorSettingsWindow::drawProjectList(EditorSettings &settings, SDL_Window *window)
{
    bool start = settings.startInProjectList();
    if (editor_checkbox::draw("Start in the project list", &start))
    {
        settings.setStartInProjectList(start);
        settings.save();
    }
    hoverHelp("Off: the editor opens the game opened last. tools\\editor.cmd FOLDER always opens FOLDER.");

    ImGui::SeparatorText("Scan folders");
    ImGui::TextWrapped("The list searches these folders, and every folder inside them, for games (folders with a "
                       "project.json), when it opens and on Rescan. build/ folders are skipped.");
    std::vector<std::string> folders = settings.scanFolders();
    std::optional<size_t> removed;
    for (size_t i = 0; i < folders.size(); ++i)
    {
        ImGui::PushID(int(i));
        if (ImGui::SmallButton("Remove"))
            removed = i;
        hoverHelp("Stop scanning this folder. Games found in it stay in the list.");
        ImGui::SameLine(0, editor_metrics::inGroup());
        ImGui::TextUnformatted(folders[i].c_str());
        ImGui::PopID();
    }
    if (folders.empty())
        ImGui::TextDisabled("None yet.");
    if (removed)
    {
        folders.erase(folders.begin() + std::ptrdiff_t(*removed));
        settings.setScanFolders(folders);
        settings.save();
    }
    if (ImGui::Button("Add..."))
        browseFolder(SCAN_FOLDER, "", window);
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginDisabled(folders.empty());
    if (ImGui::Button("Rescan"))
    {
        settings.clearRemovedProjects();
        settings.save();
        scanFoldersChanged_ = true;
    }
    ImGui::EndDisabled();
    hoverHelp("Search the folders again, bringing back games removed from the list.");
}

void EditorSettingsWindow::browseFolder(int field, const std::string &start, SDL_Window *window)
{
    {
        std::lock_guard<std::mutex> lock(chosenMutex_);
        askedFolder_ = field;
    }
    auto answer = [](void *self, const char *const *files, int) {
        auto *w = static_cast<EditorSettingsWindow *>(self);
        std::lock_guard<std::mutex> lock(w->chosenMutex_);
        if (files && files[0])
            w->chosenFolder_ = {w->askedFolder_, files[0]};
    };
    SDL_ShowOpenFolderDialog(answer, this, window, start.empty() ? nullptr : start.c_str(), false);
}

void EditorSettingsWindow::drawEmulators(EditorSettings &settings, SDL_Window *window)
{
    const ImVec4 muted = colour(monitor_style::MUTED);
    ImGui::TextColored(muted, "Play's targets, in this order. Arguments: {rom} is the ROM's path.");
    std::optional<size_t> removed;
    if (ImGui::BeginTable("##emulators", 5, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX))
    {
        const float font = ImGui::GetFontSize();
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, font * 9);
        ImGui::TableSetupColumn("Program", ImGuiTableColumnFlags_WidthStretch, 3);
        ImGui::TableSetupColumn("Arguments", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableSetupColumn("##browse", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < emulators_.size(); i++)
        {
            EmulatorEntry &e = emulators_[i];
            ImGui::PushID(int(i));
            ImGui::TableNextRow();
            bool edited = false;
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            textInput("##name", e.name);
            edited |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            textInput("##path", e.path);
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                e.path = forwardSlashes(e.path);
                edited = true;
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            textInput("##arguments", e.arguments, 0, DEFAULT_EMULATOR_ARGUMENTS);
            edited |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::TableNextColumn();
            if (ImGui::Button("Browse..."))
                browse(i, e.path, window);
            ImGui::TableNextColumn();
            if (ImGui::Button("Remove"))
                removed = i;
            if (edited)
                saveEmulators(settings);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (removed)
    {
        emulators_.erase(emulators_.begin() + std::ptrdiff_t(*removed));
        if (*removed < savedNames_.size())
            savedNames_.erase(savedNames_.begin() + std::ptrdiff_t(*removed));
        saveEmulators(settings);
    }
    if (ImGui::Button("Add emulator"))
    {
        std::string name = "Emulator";
        for (int n = 2; !emulatorNameProblem(emulators_, emulators_.size(), name).empty(); n++)
            name = "Emulator " + std::to_string(n);
        emulators_.push_back({name, "", ""});
        savedNames_.push_back(name);
        saveEmulators(settings);
    }
    if (!nameProblem_.empty())
        errorLine(nameProblem_ + " Not saved until it is fixed.");
    for (const EmulatorEntry &e : emulators_)
        if (std::error_code ignored; e.path.empty() || !std::filesystem::is_regular_file(utf8Path(e.path), ignored))
            errorLine(e.name + ": " + (e.path.empty() ? "no program chosen" : "no file at " + e.path));
}

void EditorSettingsWindow::browse(size_t emulator, const std::string &start, SDL_Window *window)
{
    // One dialog at a time (SDL's are modal to the window): the answer is for the last row asked.
    {
        std::lock_guard<std::mutex> lock(chosenMutex_);
        asked_ = emulator;
    }
    // The window lives as long as the editor, so the callback's pointer stays good.
    auto answer = [](void *self, const char *const *files, int) {
        auto *w = static_cast<EditorSettingsWindow *>(self);
        std::lock_guard<std::mutex> lock(w->chosenMutex_);
        if (files && files[0])
            w->chosen_ = {w->asked_, files[0]};
    };
    static const SDL_DialogFileFilter filters[] = {{"Programs", "exe"}, {"All files", "*"}};
    SDL_ShowOpenFileDialog(answer, this, window, filters, 2, start.empty() ? nullptr : start.c_str(), false);
}
