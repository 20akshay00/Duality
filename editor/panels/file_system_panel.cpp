#include "editor/panels/file_system_panel.h"

#include "editor/app/editor_icons.h"
#include "editor/app/editor_tooltip.h"
#include "editor/app/menu_spacing.h"
#include "editor/app/text_input.h"
#include "editor/panels/asset_drag.h"
#include "editor/panels/panel_focus.h"
#include "duality/platform/pc/monitor/monitor_style.h"

#include <cmath>

namespace {

constexpr double RESCAN_SECONDS = 2.0;

const char *iconName(ProjectFileKind kind, bool open)
{
    switch (kind)
    {
    case ProjectFileKind::Folder: return open ? "folder_open" : "folder";
    case ProjectFileKind::Scene: return "scene";
    case ProjectFileKind::Script: return "script";
    case ProjectFileKind::Art: return "art";
    case ProjectFileKind::Map: return "map";
    case ProjectFileKind::TileSet: return "tileset";
    case ProjectFileKind::Sound: return "sound";
    case ProjectFileKind::Music: return "music";
    case ProjectFileKind::Font: return "font";
    case ProjectFileKind::Project: return "project";
    case ProjectFileKind::Input: return "input";
    case ProjectFileKind::Text: return "text";
    default: return "file";
    }
}

// What scenes call the asset, for the tooltip ("Texture \"robot\"").
std::string assetRole(const ProjectFileEntry &e)
{
    if (e.assetName.empty())
        return "";
    switch (e.kind)
    {
    case ProjectFileKind::Art: return "Texture \"" + e.assetName + "\"";
    case ProjectFileKind::Scene: return "Scene \"" + e.assetName + "\"";
    case ProjectFileKind::Map: return "Map, its scene \"" + e.assetName + "\"";
    case ProjectFileKind::Sound:
    case ProjectFileKind::Music: return "Sound \"" + e.assetName + "\"";
    case ProjectFileKind::Font: return "Font \"" + e.assetName + "\"";
    default: return "";
    }
}

// The drag payload type for an asset, or nullptr.
const char *dragType(const ProjectFileEntry &e)
{
    if (e.assetName.empty())
        return nullptr;
    switch (e.kind)
    {
    case ProjectFileKind::Art: return asset_drag::TEXTURE;
    case ProjectFileKind::Scene:
    case ProjectFileKind::Map: return asset_drag::SCENE;
    case ProjectFileKind::Sound:
    case ProjectFileKind::Music: return asset_drag::SOUND;
    case ProjectFileKind::Font: return asset_drag::FONT;
    default: return nullptr;
    }
}

} // namespace

std::optional<FileSystemAction> FileSystemPanel::draw(const EditorProject &project, const std::string &activeScene)
{
    action_.reset();
    ImGui::Begin("FileSystem");
    if (!project.isOpen())
    {
        ImGui::TextDisabled("No project open (File > Open Project).");
        outlineFocusedPanel();
        ImGui::End();
        return std::nullopt;
    }
    const double now = ImGui::GetTime();
    if (scannedFolder_ != project.folder() || scannedAt_ < 0 || now - scannedAt_ > RESCAN_SECONDS)
    {
        tree_ = scanProjectFiles(project.folder());
        scannedFolder_ = project.folder();
        scannedAt_ = now;
    }
    if (selected_.empty() && !activeScene.empty())
        selected_ = "scenes/" + activeScene + ".scene.json";

    ImGui::SetNextItemWidth(-1);
    textInput("##filter", filter_, 0, "Filter files");
    ImGui::Dummy({0, std::round(2 * ImGui::GetStyle().FontScaleDpi)});

    // Files dragged in from the file manager: outline the folder they'd land in (from
    // last frame's rows; SDL sends no mouse moves during such a drag, so no hover).
    dropTarget_ = osDragPoint_ ? dropFolderAt(*osDragPoint_) : "";
    dropRows_.clear();

    ImGui::BeginChild("##files");
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, 0}); // rows touch, as the scene tree's
    for (const ProjectFileEntry &e : tree_.children)
        if (projectFileMatches(e, filter_))
            drawEntry(e, 0, project);
    ImGui::PopStyleVar();
    ImGui::EndChild();
    reveal_.clear();

    outlineFocusedPanel();
    ImGui::End();
    return action_;
}

void FileSystemPanel::drawEntry(const ProjectFileEntry &e, int depth, const EditorProject &project)
{
    ImGui::PushID(e.path.c_str());
    const bool isFolder = e.kind == ProjectFileKind::Folder;
    const bool filtering = !filter_.empty();
    const bool wasOpen = isFolder && ImGui::GetStateStorage()->GetBool(ImGui::GetID("##open"), false);

    TreeRowLook look;
    look.name = e.name;
    look.icon = &editorIcons().file(iconName(e.kind, wasOpen || (isFolder && filtering)));
    look.depth = depth;
    look.hasChildren = isFolder && !e.children.empty();
    look.defaultOpen = false;
    look.showOpen = filtering;
    look.selected = selected_ == e.path;
    look.forceOpen = isFolder && reveal_.rfind(e.path + "/", 0) == 0;
    look.tooltip = e.path;
    if (const std::string role = assetRole(e); !role.empty())
        look.tooltip += "\n" + role;
    if (e.kind == ProjectFileKind::Scene && e.assetName == project.settings().startScene)
        look.tooltip += "\nThe start scene";

    row_.begin(look);
    if (ImGui::IsItemVisible())
    {
        const size_t slash = e.path.rfind('/');
        dropRows_.push_back({ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                             isFolder ? e.path : (slash == std::string::npos ? "" : e.path.substr(0, slash))});
        if (isFolder && !dropTarget_.empty() && e.path == dropTarget_)
            ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), monitor_style::BOTTOM,
                                                0.0f, 0, std::round(ImGui::GetStyle().FontScaleDpi));
    }
    if (e.path == reveal_)
        ImGui::SetScrollHereY();
    if (const char *type = dragType(e))
        asset_drag::source(type, e.assetName, e.name);
    {
        const MenuSpacing spacing;
        if (ImGui::BeginPopupContextItem("file"))
        {
            if (const std::optional<FileSystemAction> open = openAction(e); open && !isFolder &&
                                                                              open->kind != FileSystemAction::Kind::OpenExternal &&
                                                                              ImGui::MenuItem("Open"))
                action_ = open;
            if (!isFolder && ImGui::MenuItem("Open in its program"))
                action_ = FileSystemAction{FileSystemAction::Kind::OpenExternal, e.path, ""};
            if (ImGui::MenuItem(isFolder ? "Show in file manager" : "Show in folder"))
                action_ = FileSystemAction{FileSystemAction::Kind::ShowInFolder, e.path, ""};
            ImGui::Separator();
            if (ImGui::MenuItem("Copy path"))
                ImGui::SetClipboardText(e.path.c_str());
            if (!e.assetName.empty() && ImGui::MenuItem("Copy name", ("\"" + e.assetName + "\"").c_str()))
                ImGui::SetClipboardText(e.assetName.c_str());
            ImGui::EndPopup();
        }
    }
    const TreeRowEvents ev = row_.end(look);
    if (ev.select)
    {
        selected_ = e.path;
        clicked_ = true;
    }
    const bool enter = look.selected && ImGui::IsWindowFocused() &&
                       (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
    if (ev.doubleClicked || enter)
    {
        if (isFolder)
        {
            const ImGuiID id = ImGui::GetID("##open");
            ImGui::GetStateStorage()->SetBool(id, !ImGui::GetStateStorage()->GetBool(id, false));
        }
        else
            action_ = openAction(e);
    }
    if (ev.open && isFolder)
        for (const ProjectFileEntry &child : e.children)
            if (projectFileMatches(child, filter_))
                drawEntry(child, depth + 1, project);
    ImGui::PopID();
}

namespace {

const ProjectFileEntry *findEntry(const ProjectFileEntry &e, const std::string &path)
{
    if (e.path == path)
        return &e;
    for (const ProjectFileEntry &c : e.children)
        if (path.rfind(c.path, 0) == 0)
            if (const ProjectFileEntry *found = findEntry(c, path))
                return found;
    return nullptr;
}

} // namespace

std::string FileSystemPanel::dropFolderAt(ImVec2 point) const
{
    for (const DropRow &r : dropRows_)
        if (point.x >= r.min.x && point.x < r.max.x && point.y >= r.min.y && point.y < r.max.y)
            return r.folder;
    return "";
}

void FileSystemPanel::reveal(const std::string &path)
{
    rescan();
    selected_ = path;
    reveal_ = path;
    clicked_ = true;
}

const ProjectFileEntry *FileSystemPanel::selectedEntry() const
{
    return selected_.empty() ? nullptr : findEntry(tree_, selected_);
}

std::optional<FileSystemAction> FileSystemPanel::openAction(const ProjectFileEntry &e) const
{
    using Kind = FileSystemAction::Kind;
    switch (e.kind)
    {
    case ProjectFileKind::Folder: return std::nullopt;
    case ProjectFileKind::Scene:
        if (!e.assetName.empty())
            return FileSystemAction{Kind::OpenScene, e.path, e.assetName};
        return FileSystemAction{Kind::OpenScript, e.path, ""}; // a scene the build doesn't read: as text
    case ProjectFileKind::Script:
    case ProjectFileKind::Project:
    case ProjectFileKind::Input:
    case ProjectFileKind::Text:
    case ProjectFileKind::Font: return FileSystemAction{Kind::OpenScript, e.path, ""};
    default: return FileSystemAction{Kind::OpenExternal, e.path, ""};
    }
}
