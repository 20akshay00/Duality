#include "editor/panels/project_list_view.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/project/project_list/new_game.h"
#include "editor/widgets/editor_checkbox.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/text_input.h"
#include "third_party/lodepng/lodepng.h"

#include "imgui.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iterator>

namespace {

constexpr float ICON = 32; // the DS's icon size, drawn at the UI's scale

std::string lastOpenedText(int64_t seconds)
{
    if (seconds <= 0)
        return "";
    const std::time_t t = std::time_t(seconds);
    const std::tm *local = std::localtime(&t);
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M", local);
    return text;
}

// A five-pointed star in the box at `min`, `size` wide: filled for a favourite, an outline otherwise.
void drawStar(ImDrawList *draw, ImVec2 min, float size, bool filled, ImU32 colour)
{
    const ImVec2 centre{min.x + size / 2, min.y + size / 2 + size * 0.04f};
    const float outer = size * 0.48f, inner = outer * 0.42f;
    ImVec2 points[10];
    for (int i = 0; i < 10; ++i)
    {
        const float angle = -1.5707963f + float(i) * 0.6283185f;
        const float r = i % 2 ? inner : outer;
        points[i] = {centre.x + r * std::cos(angle), centre.y + r * std::sin(angle)};
    }
    if (filled)
        draw->AddConcavePolyFilled(points, 10, colour);
    else
        draw->AddPolyline(points, 10, colour, ImDrawFlags_Closed, editor_metrics::scaled(1));
}

// A DS icon: a 16-colour BMP (colour 0 is transparent, as on the DS) or a PNG.
SDL_Surface *loadIcon(const std::string &path)
{
    const bool png = path.size() > 4 && (path.ends_with(".png") || path.ends_with(".PNG"));
    if (!png)
    {
        SDL_Surface *s = SDL_LoadBMP(path.c_str());
        if (s && SDL_GetSurfacePalette(s))
            SDL_SetSurfaceColorKey(s, true, 0);
        return s;
    }
    std::ifstream in(utf8Path(path), std::ios::binary);
    const std::vector<unsigned char> file{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::vector<unsigned char> rgba;
    unsigned w = 0, h = 0;
    if (lodepng::decode(rgba, w, h, file) != 0)
        return nullptr;
    SDL_Surface *s = SDL_CreateSurface(int(w), int(h), SDL_PIXELFORMAT_RGBA32);
    if (s)
        for (unsigned y = 0; y < h; ++y)
            SDL_memcpy(static_cast<unsigned char *>(s->pixels) + size_t(y) * size_t(s->pitch), &rgba[size_t(y) * w * 4],
                       size_t(w) * 4);
    return s;
}

} // namespace

void ProjectListView::releaseTextures()
{
    for (auto &[path, texture] : icons_)
        if (texture)
            SDL_DestroyTexture(texture);
    icons_.clear();
}

SDL_Texture *ProjectListView::icon(SDL_Renderer *renderer, const std::string &path)
{
    const auto known = icons_.find(path);
    if (known != icons_.end())
        return known->second;
    SDL_Texture *texture = nullptr;
    if (SDL_Surface *surface = loadIcon(path))
    {
        texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_DestroySurface(surface);
        if (texture)
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST); // pixel art: no smoothing
    }
    icons_[path] = texture;
    return texture;
}

std::optional<ProjectListAction> ProjectListView::draw(SDL_Renderer *renderer, const std::string &defaultIcon,
                                                       const std::vector<std::string> &tags, bool anyScanFolder,
                                                       bool scanning)
{
    using Kind = ProjectListAction::Kind;
    std::optional<ProjectListAction> action;
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Project list", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus);

    // The bar: filter, tag and sort on the left; what adds games on the right.
    ImGui::SetNextItemWidth(editor_metrics::scaled(240));
    textInput("##filter", filter_, 0, "Filter by title or folder");
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    ImGui::SetNextItemWidth(editor_metrics::scaled(140));
    if (!tag_.empty() && std::find(tags.begin(), tags.end(), tag_) == tags.end())
        tag_.clear(); // the last game with it lost it
    if (ImGui::BeginCombo("##tag", tag_.empty() ? "All tags" : tag_.c_str()))
    {
        if (ImGui::Selectable("All tags", tag_.empty()))
            tag_.clear();
        for (const std::string &t : tags)
            if (ImGui::Selectable(t.c_str(), t == tag_))
                tag_ = t;
        ImGui::EndCombo();
    }
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    ImGui::SetNextItemWidth(editor_metrics::scaled(140));
    const char *SORTS[] = {"Last opened", "Title", "Folder"};
    if (ImGui::BeginCombo("##sort", SORTS[int(sort_)]))
    {
        for (int i = 0; i < 3; ++i)
            if (ImGui::Selectable(SORTS[i], i == int(sort_)))
                sort_ = ProjectListSort(i);
        ImGui::EndCombo();
    }
    bool anyMissing = false;
    for (const ProjectListRow &r : rows_)
        anyMissing |= r.missing;
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *RIGHT[] = {"Remove missing", "Scan folders...", "Rescan", "Open project...", "New game..."};
    float rightWidth = 0;
    for (int i = anyMissing ? 0 : 1; i < 5; ++i)
        rightWidth += ImGui::CalcTextSize(RIGHT[i]).x + style.FramePadding.x * 2 + editor_metrics::inGroup();
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - rightWidth + editor_metrics::inGroup()));
    if (anyMissing)
    {
        if (ImGui::Button(RIGHT[0]))
            action = ProjectListAction{Kind::RemoveMissing, "", ""};
        ImGui::SetItemTooltip("Take every greyed game (its folder or project.json is gone) out of the list.");
        ImGui::SameLine(0, editor_metrics::inGroup());
    }
    if (ImGui::Button(RIGHT[1]))
        action = ProjectListAction{Kind::ScanFolders, "", ""};
    ImGui::SetItemTooltip("The folders searched for games, in the editor's settings.");
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginDisabled(!anyScanFolder || scanning);
    if (ImGui::Button(RIGHT[2]))
        action = ProjectListAction{Kind::Rescan, "", ""};
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Search the scan folders again, bringing back games removed from the list.");
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (ImGui::Button(RIGHT[3]))
        action = ProjectListAction{Kind::OpenOther, "", ""};
    ImGui::SetItemTooltip("Open a game's folder (one with a project.json) and add it to the list.");
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (ImGui::Button(RIGHT[4]))
        action = ProjectListAction{Kind::NewGame, "", ""};
    ImGui::SetItemTooltip("Make a new, empty game in a folder of its own, and open it.");
    ImGui::Dummy({0, editor_metrics::betweenGroups()});
    if (!problem_.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, monitor_style::ERR);
        ImGui::TextWrapped("%s", problem_.c_str());
        ImGui::PopStyleColor();
    }

    if (scanning)
        ImGui::TextDisabled("Scanning the scan folders for games...");
    const std::vector<size_t> order = projectListOrder(rows_, sort_, filter_, tag_);
    if (rows_.empty() && !scanning)
        ImGui::TextDisabled("No games yet. Make one with New game, add a folder that holds games under Scan folders, "
                            "or open a game's folder.");
    else if (order.empty())
        ImGui::TextDisabled("No game matches the filter.");
    else if (ImGui::BeginTable("##projects", 6,
                               ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp |
                                   ImGuiTableFlags_PadOuterX))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, editor_metrics::scaled(16));
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, editor_metrics::scaled(ICON));
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 2);
        ImGui::TableSetupColumn("Folder", ImGuiTableColumnFlags_WidthStretch, 3);
        ImGui::TableSetupColumn("Console", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Last opened", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (size_t i : order)
            drawRow(rows_[i], renderer, defaultIcon, action);
        ImGui::EndTable();
    }
    drawDialogs(action);
    drawNewGame(action, SDL_GetRenderWindow(renderer));
    ImGui::End();
    return action;
}

void ProjectListView::drawRow(const ProjectListRow &row, SDL_Renderer *renderer, const std::string &defaultIcon,
                              std::optional<ProjectListAction> &action)
{
    using Kind = ProjectListAction::Kind;
    const float height = editor_metrics::scaled(ICON);
    const std::string &folder = row.known.folder;
    ImGui::PushID(folder.c_str());
    ImGui::TableNextRow(0, height);

    // The row's selectable spans every column; the star and the cells draw over it.
    ImGui::TableNextColumn();
    const ImVec2 cell = ImGui::GetCursorScreenPos();
    if (ImGui::Selectable("##row", selected_ == folder,
                          ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap |
                              ImGuiSelectableFlags_AllowDoubleClick,
                          {0, height}))
    {
        selected_ = folder;
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !row.missing)
            action = ProjectListAction{Kind::Open, folder, ""};
    }
    if (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter) && !row.missing)
        action = ProjectListAction{Kind::Open, folder, ""};
    if (ImGui::BeginPopupContextItem("##menu"))
    {
        selected_ = folder;
        if (ImGui::MenuItem("Open", "Double-click", false, !row.missing))
            action = ProjectListAction{Kind::Open, folder, ""};
        if (ImGui::MenuItem("Rename...", nullptr, false, !row.missing))
        {
            renaming_ = folder;
            dialogText_ = row.title;
            openRename_ = true;
        }
        if (ImGui::MenuItem("Duplicate", nullptr, false, !row.missing))
            action = ProjectListAction{Kind::Duplicate, folder, ""};
        if (ImGui::MenuItem("Tags..."))
        {
            tagging_ = folder;
            dialogText_.clear();
            for (const std::string &t : row.known.tags)
                dialogText_ += (dialogText_.empty() ? "" : ", ") + t;
            openTags_ = true;
        }
        if (ImGui::MenuItem("Show in Explorer", nullptr, false, !row.missing))
            action = ProjectListAction{Kind::ShowInExplorer, folder, ""};
        ImGui::Separator();
        if (ImGui::MenuItem("Remove from the list"))
            action = ProjectListAction{Kind::Remove, folder, ""};
        ImGui::SetItemTooltip("Its files stay. Scans skip it until Rescan.");
        ImGui::EndPopup();
    }
    // The star: its own button, submitted after the selectable so it takes the clicks over it.
    const float star = editor_metrics::scaled(16);
    const ImVec2 starAt{cell.x, cell.y + (height - star) / 2};
    ImGui::SetCursorScreenPos(starAt);
    if (ImGui::InvisibleButton("##star", {star, star}))
        action = ProjectListAction{Kind::ToggleFavourite, folder, ""};
    ImGui::SetItemTooltip(row.known.favourite ? "A favourite: kept at the top. Click to unmark."
                                              : "Mark as a favourite, kept at the top.");
    const ImU32 starColour = ImGui::GetColorU32(row.known.favourite ? ImGuiCol_CheckMark
                                                : ImGui::IsItemHovered() ? ImGuiCol_Text
                                                                         : ImGuiCol_TextDisabled);
    drawStar(ImGui::GetWindowDrawList(), starAt, star, row.known.favourite, starColour);

    ImGui::TableNextColumn();
    const ImVec2 iconAt = ImGui::GetCursorScreenPos();
    if (SDL_Texture *t = icon(renderer, row.iconPath.empty() ? defaultIcon : row.iconPath))
        ImGui::GetWindowDrawList()->AddImage(ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(t))), iconAt,
                                             {iconAt.x + height, iconAt.y + height}, {0, 0}, {1, 1},
                                             row.missing ? IM_COL32(255, 255, 255, 80) : IM_COL32_WHITE);

    // Text cells, centred on the icon's height.
    const float textTop = (height - ImGui::GetTextLineHeight()) / 2;
    if (row.missing)
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
    const auto text = [&](const std::string &s) {
        ImGui::TableNextColumn();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + textTop);
        ImGui::TextUnformatted(s.c_str());
    };
    std::string title = row.title;
    for (const std::string &t : row.known.tags)
        title += "  [" + t + "]";
    text(title);
    text(row.missing ? folder + "  (missing)" : folder);
    text(row.console);
    text(lastOpenedText(row.known.lastOpened));
    if (row.missing)
        ImGui::PopStyleColor();
    ImGui::PopID();
}

void ProjectListView::drawDialogs(std::optional<ProjectListAction> &action)
{
    using Kind = ProjectListAction::Kind;
    const auto dialog = [&](const char *name, bool &opening, std::string &folder, const char *label, Kind kind) {
        if (opening)
        {
            ImGui::OpenPopup(name);
            opening = false;
        }
        if (!ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;
        ImGui::TextUnformatted(label);
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(editor_metrics::scaled(320));
        const bool enter = textInput("##text", dialogText_, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Spacing();
        if (ImGui::Button("OK") || enter)
        {
            action = ProjectListAction{kind, folder, dialogText_};
            folder.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine(0, editor_metrics::inGroup());
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            folder.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    };
    dialog("Rename game", openRename_, renaming_, "The game's title (project.json \"title\"):", Kind::Rename);
    dialog("Tags", openTags_, tagging_, "Tags, separated by commas (kept in the editor's settings):", Kind::SetTags);
}

void ProjectListView::openNewGame(const std::string &parent)
{
    newGameName_.clear();
    newGameParent_ = parent;
    newGameProblem_.clear();
    newGameAgentNotes_ = false;
    openNewGame_ = true;
}

void ProjectListView::drawNewGame(std::optional<ProjectListAction> &action, SDL_Window *window)
{
    const char *NAME = "New game";
    if (openNewGame_)
    {
        ImGui::OpenPopup(NAME);
        openNewGame_ = false;
    }
    // A fixed width: the fields and the wrapped lines under them fit it, so typing doesn't widen the dialog.
    const ImGuiStyle &style = ImGui::GetStyle();
    const float labelWidth = std::max(ImGui::CalcTextSize("Name").x, ImGui::CalcTextSize("Folder").x);
    const float field = editor_metrics::scaled(360);
    const float width = style.WindowPadding.x * 2 + labelWidth + editor_metrics::betweenGroups() + field;
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, FLT_MAX});
    if (!ImGui::BeginPopupModal(NAME, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    {
        std::lock_guard<std::mutex> lock(chosenMutex_);
        if (chosenParent_)
            newGameParent_ = normalProjectFolder(*chosenParent_);
        chosenParent_.reset();
    }
    // Where the fields start, from the window's left edge (its padding included).
    const float fieldX = ImGui::GetCursorPosX() + labelWidth + editor_metrics::betweenGroups();
    const auto wrappedLine = [&](ImU32 colour, const std::string &text) {
        ImGui::SetCursorPosX(fieldX);
        ImGui::PushStyleColor(ImGuiCol_Text, colour);
        ImGui::PushTextWrapPos(fieldX + field);
        ImGui::TextWrapped("%s", text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    };
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Name");
    ImGui::SameLine(fieldX);
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(field);
    bool enter = textInput("##name", newGameName_, ImGuiInputTextFlags_EnterReturnsTrue, "The game's title");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Folder");
    ImGui::SameLine(fieldX);
    ImGui::SetNextItemWidth(field - ImGui::CalcTextSize("Browse...").x - style.FramePadding.x * 2 -
                            editor_metrics::inGroup());
    enter |= textInput("##parent", newGameParent_, ImGuiInputTextFlags_EnterReturnsTrue, "Where the game's folder goes");
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (ImGui::Button("Browse..."))
    {
        auto answer = [](void *self, const char *const *files, int) {
            auto *view = static_cast<ProjectListView *>(self);
            std::lock_guard<std::mutex> lock(view->chosenMutex_);
            if (files && files[0])
                view->chosenParent_ = files[0];
        };
        SDL_ShowOpenFolderDialog(answer, this, window, newGameParent_.empty() ? nullptr : newGameParent_.c_str(), false);
    }
    // What will be made: the folder's name follows project.json's rule for "name".
    const std::string folderName = newGameName(newGameName_);
    const ImU32 muted = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    if (folderName.empty())
        wrappedLine(muted, "The folder and ROM are named from the title.");
    else
        wrappedLine(muted, "Makes " + normalProjectFolder(newGameParent_) + "/" + folderName + ", with " + folderName +
                               ".nds");
    ImGui::SetCursorPosX(fieldX);
    editor_checkbox::draw("Add notes for coding agents", &newGameAgentNotes_);
    ImGui::SetItemTooltip("Adds AGENTS.md, which tells a coding agent how a duality game is written, built and checked,\n"
                          "and a CLAUDE.md that points Claude Code to it. You can edit or delete both.");
    if (!newGameProblem_.empty())
        wrappedLine(ImGui::GetColorU32(monitor_style::ERR), newGameProblem_);
    ImGui::Spacing();
    ImGui::BeginDisabled(folderName.empty() || newGameParent_.empty());
    if (ImGui::Button("Create") || (enter && !folderName.empty() && !newGameParent_.empty()))
    {
        action = ProjectListAction{ProjectListAction::Kind::Create, newGameParent_, newGameName_, newGameAgentNotes_};
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        newGameProblem_.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
