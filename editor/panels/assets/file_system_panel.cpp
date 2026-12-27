#include "editor/panels/assets/file_system_panel.h"

#include "editor/widgets/editor_icons.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/text_input.h"
#include "editor/widgets/asset_drag.h"
#include "editor/widgets/panel_focus.h"
#include "editor/project/game_folder/recycle_bin.h"
#include "editor/project/game_folder/file_operations.h"
#include "duality/pc_tools/monitor/monitor_style.h"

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
    case ProjectFileKind::Model: return "model";
    case ProjectFileKind::Sound: return "sound";
    case ProjectFileKind::Music: return "music";
    case ProjectFileKind::Font: return "font";
    case ProjectFileKind::Project: return "project";
    case ProjectFileKind::Input: return "input";
    case ProjectFileKind::Material:
    case ProjectFileKind::Story:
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
    case ProjectFileKind::Model: return "Model, its scene \"" + e.assetName + "\" (drag it into the 3D view)";
    case ProjectFileKind::Sound:
    case ProjectFileKind::Music: return "Sound \"" + e.assetName + "\"";
    case ProjectFileKind::Font: return "Font \"" + e.assetName + "\"";
    case ProjectFileKind::Material: return "Material \"" + e.assetName + "\"";
    case ProjectFileKind::Story: return "Story \"" + e.assetName + "\" (opens in the Story panel)";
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
    case ProjectFileKind::Model: return asset_drag::MODEL;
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
    if (!ImGui::Begin("FileSystem")) // hidden (another tab of its dock, or collapsed): no scan, no rows
    {
        dropTarget_.clear();
        dropRows_.clear();
        ImGui::End();
        return std::nullopt;
    }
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
    ImGui::Dummy({0, editor_metrics::joined()}); // as the scene tree's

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
    // The space below the rows: the project folder (drop here, or right-click: New folder).
    const ImVec2 rest = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("##rest", {std::max(rest.x, 1.0f), std::max(rest.y, ImGui::GetFrameHeight())});
    dropTarget("");
    if (ImGui::BeginPopupContextItem("##restMenu"))
    {
        if (ImGui::MenuItem("New folder..."))
            startDialog(1, "", "");
        if (ImGui::MenuItem("New chip sound..."))
            startDialog(4, "sounds", "blip");
        if (ImGui::MenuItem("New material..."))
            startDialog(5, "materials", "material");
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    reveal_.clear();
    // Keys on the selected row.
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !selected_.empty() && !ImGui::GetIO().WantTextInput)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_F2))
            startDialog(2, selected_, selected_.substr(selected_.rfind('/') + 1));
        if (ImGui::IsKeyPressed(ImGuiKey_Delete))
            startDialog(3, selected_, "");
    }
    drawDialogs();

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
    else if (ImGui::BeginDragDropSource())
    {
        ImGui::SetDragDropPayload("DL_FILE", e.path.c_str(), e.path.size() + 1);
        ImGui::TextUnformatted(e.name.c_str());
        ImGui::EndDragDropSource();
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        dragged_ = e.path;
    if (isFolder)
        dropTarget(e.path);
    {
        const editor_metrics::MenuSpacing spacing;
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
            ImGui::Separator();
            const size_t slash = e.path.rfind('/');
            const std::string folder = isFolder ? e.path : (slash == std::string::npos ? "" : e.path.substr(0, slash));
            if (ImGui::MenuItem("New folder..."))
                startDialog(1, folder, "");
            if (ImGui::MenuItem("New chip sound..."))
                startDialog(4, folder == "sounds" || folder.rfind("sounds/", 0) == 0 ? folder : "sounds", "blip");
            if (ImGui::MenuItem("New material..."))
                startDialog(5, folder == "materials" || folder.rfind("materials/", 0) == 0 ? folder : "materials", "material");
            if (ImGui::MenuItem("Rename...", "F2"))
                startDialog(2, e.path, e.name);
            if (ImGui::MenuItem("Delete", "Del"))
                startDialog(3, e.path, "");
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

void FileSystemPanel::dropTarget(const std::string &folder)
{
    if (!ImGui::BeginDragDropTarget())
        return;
    for (const char *type :
         {asset_drag::TEXTURE, asset_drag::SCENE, asset_drag::MODEL, asset_drag::SOUND, asset_drag::FONT, "DL_FILE"})
        if (const ImGuiPayload *p = ImGui::AcceptDragDropPayload(type); p && p->IsDelivery() && !dragged_.empty())
        {
            const size_t slash = dragged_.rfind('/');
            const std::string from = slash == std::string::npos ? "" : dragged_.substr(0, slash);
            if (folder != from && folder != dragged_)
                action_ = FileSystemAction{FileSystemAction::Kind::Move, dragged_, folder};
            dragged_.clear();
        }
    ImGui::EndDragDropTarget();
}

void FileSystemPanel::startDialog(int dialog, const std::string &path, const std::string &name)
{
    dialog_ = opening_ = dialog;
    dialogPath_ = path;
    dialogName_ = name;
}

void FileSystemPanel::drawDialogs()
{
    static const char *TITLES[] = {"", "New folder", "Rename", "Delete", "New chip sound", "New material"};
    if (opening_)
    {
        ImGui::OpenPopup(TITLES[opening_]);
        opening_ = 0;
    }
    if (dialog_ == 0 || !ImGui::BeginPopupModal(TITLES[dialog_], nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    using Kind = FileSystemAction::Kind;
    bool done = false;
    if (dialog_ == 3)
    {
        ImGui::Text("Delete %s?", dialogPath_.c_str());
        ImGui::TextDisabled(hasRecycleBin() ? "It goes to the Recycle Bin." : "This can't be undone.");
        ImGui::TextDisabled("Scenes that use it will report it when the game builds.");
        if (ImGui::Button("Delete"))
        {
            action_ = FileSystemAction{Kind::Delete, dialogPath_, ""};
            done = true;
        }
    }
    else
    {
        ImGui::TextUnformatted(dialog_ != 2 ? (dialogPath_.empty() ? "In the project folder" : ("In " + dialogPath_).c_str())
                                            : ("Rename " + dialogPath_).c_str());
        if (dialog_ == 4)
            ImGui::TextDisabled("NAME.sfx.json: a sound effect made by the DS's tone channels; play it as \"%s\"",
                                (dialogPath_.size() > 7 ? dialogPath_.substr(7) + "/" + dialogName_ : dialogName_).c_str());
        if (dialog_ == 5)
            ImGui::TextDisabled("NAME.material.json: how a mesh's surface looks; a mesh's Material Override names it \"%s\"",
                                (dialogPath_.size() > 10 ? dialogPath_.substr(10) + "/" + dialogName_ : dialogName_).c_str());
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
        const bool enter = textInput("##name", dialogName_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        const std::string problem = fileNameProblem(dialogName_);
        if (!problem.empty() && !dialogName_.empty())
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "%s", problem.c_str());
        if (dialog_ == 2)
            ImGui::TextDisabled("Scenes that name it are updated.");
        ImGui::BeginDisabled(!problem.empty());
        if ((ImGui::Button(dialog_ == 2 ? "Rename" : "Make") || enter) && problem.empty())
        {
            action_ = FileSystemAction{dialog_ == 1 ? Kind::NewFolder : dialog_ == 4 ? Kind::NewChipSound
                                       : dialog_ == 5 ? Kind::NewMaterial : Kind::Rename,
                                       dialogPath_, dialogName_};
            done = true;
        }
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        done = true;
    if (done)
    {
        dialog_ = 0;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

const ProjectFileEntry *FileSystemPanel::selectedEntry() const
{
    return selected_.empty() ? nullptr : findEntry(tree_, selected_);
}

std::optional<FileSystemAction> FileSystemPanel::openAction(const ProjectFileEntry &e) const
{
    using Kind = FileSystemAction::Kind;
    if (e.path == "strings.csv")
        return FileSystemAction{Kind::OpenStrings, e.path, ""};
    switch (e.kind)
    {
    case ProjectFileKind::Folder: return std::nullopt;
    case ProjectFileKind::Scene:
        if (!e.assetName.empty())
            return FileSystemAction{Kind::OpenScene, e.path, e.assetName};
        return FileSystemAction{Kind::OpenScript, e.path, ""}; // a scene the build doesn't read: as text
    case ProjectFileKind::Story:
        if (!e.assetName.empty())
            return FileSystemAction{Kind::OpenStory, e.path, e.assetName};
        return FileSystemAction{Kind::OpenScript, e.path, ""}; // a part stories INCLUDE
    case ProjectFileKind::Script:
    case ProjectFileKind::Project:
    case ProjectFileKind::Input:
    case ProjectFileKind::Text:
    case ProjectFileKind::Material:
    case ProjectFileKind::Font: return FileSystemAction{Kind::OpenScript, e.path, ""};
    default: return FileSystemAction{Kind::OpenExternal, e.path, ""};
    }
}
