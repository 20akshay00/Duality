#include "editor/panels/strings/strings_panel.h"

#include "duality/asset_pipeline/fonts/latin1_text.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/project/strings/string_sheet.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/text_input.h"
#include "editor/widgets/text_match.h"

#include <algorithm>
#include <cctype>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// The build's complaint about a text the DS fonts can't show; "" if they can.
std::string fontProblem(const std::string &text)
{
    std::string latin1, error;
    return latin1FromUtf8(text, latin1, error) ? "" : error;
}

// A cell's text field: true when an edit ended (Enter, or the field let go) with new text in `text`.
bool cellInput(const char *id, std::string &text, const char *hint, bool multiline = false, float height = 0)
{
    if (multiline)
        ImGui::InputTextMultiline(id, text.data(), text.capacity() + 1, {-FLT_MIN, height},
                                  ImGuiInputTextFlags_CallbackResize, text_input_detail::resize, &text);
    else
    {
        ImGui::SetNextItemWidth(-FLT_MIN);
        textInput(id, text, 0, hint);
    }
    return ImGui::IsItemDeactivatedAfterEdit();
}

} // namespace

bool StringsPanel::shown(const StringSheet &sheet, int row) const
{
    if (filter_.empty())
        return true;
    if (containsNoCase(sheet.table().rows[size_t(row)].key, filter_))
        return true;
    for (int l = 0; l < sheet.languageCount(); l++)
        if (containsNoCase(sheet.text(row, l), filter_))
            return true;
    return false;
}

StringsPanel::Request StringsPanel::draw(StringSheet &sheet, const std::vector<std::string> &loadErrors, ImFont *mono)
{
    Request request;
    focused_ = false;
    if (!open_)
        return request;
    const std::string title = std::string("Strings") + (sheet.isDirty() ? " *" : "") + WINDOW_ID;
    if (ImGui::Begin(title.c_str(), &open_))
    {
        focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        if (!sheet.isOpen())
        {
            if (loadErrors.empty())
            {
                ImGui::TextColored(colour(monitor_style::MUTED), "This game has no strings.csv.");
                ImGui::TextWrapped("A Label whose text is one of its keys shows that key's text in the "
                                   "console's language.");
                if (ImGui::Button("Create strings.csv"))
                    request.create = true;
            }
            else
            {
                ImGui::TextColored(colour(monitor_style::ERR), "strings.csv can't be read:");
                for (const std::string &e : loadErrors)
                    ImGui::TextWrapped("%s", e.c_str());
                if (ImGui::Button("Open in code editor"))
                    request.openInCodeEditor = true;
                ImGui::SameLine(0, editor_metrics::inGroup());
                if (ImGui::Button("Read it again"))
                    request.reload = true;
            }
        }
        else
        {
            if (selected_ >= sheet.rowCount())
                selected_ = -1;
            drawToolbar(sheet, request);
            const float rowLines = selected_ >= 0 ? float(sheet.languageCount()) : 0;
            const float detail = selected_ >= 0 ? ImGui::GetFrameHeightWithSpacing() +
                                                      rowLines * (ImGui::GetTextLineHeight() * 3 +
                                                                  ImGui::GetStyle().FramePadding.y * 2 +
                                                                  ImGui::GetFrameHeightWithSpacing())
                                                : 0;
            drawGrid(sheet, std::max(ImGui::GetContentRegionAvail().y - detail, ImGui::GetFrameHeight() * 4), mono);
            if (selected_ >= 0)
                drawSelectedRow(sheet);

            // The panel's own undo and save, while it has focus and no field is being typed in (a
            // field's Ctrl+Z is its own).
            if (focused_ && !ImGui::IsAnyItemActive())
            {
                if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z))
                    sheet.undo();
                else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) ||
                         ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
                    sheet.redo();
            }
            if (focused_ && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))
                request.save = true;
            drawNameDialog(sheet, request);
        }
    }
    ImGui::End();
    return request;
}

void StringsPanel::drawToolbar(StringSheet &sheet, Request &request)
{
    if (ImGui::Button("Add key"))
    {
        naming_ = Naming::AddKey;
        name_.clear();
    }
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (ImGui::Button("Add language"))
    {
        naming_ = Naming::AddLanguage;
        name_.clear();
    }
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginDisabled(!sheet.isDirty());
    if (ImGui::Button("Save"))
        request.save = true;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Ctrl+S in the panel. Play and closing save too.");
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    textInput("##filter", filter_, 0, "Filter keys and text");

    int missing = 0;
    for (int r = 0; r < sheet.rowCount(); r++)
        for (int l = 0; l < sheet.languageCount(); l++)
            missing += sheet.missing(r, l) ? 1 : 0;
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(colour(monitor_style::MUTED), "%d key%s", sheet.rowCount(), sheet.rowCount() == 1 ? "" : "s");
    if (missing > 0)
    {
        ImGui::SameLine(0, editor_metrics::inGroup());
        ImGui::TextColored(colour(monitor_style::WARN), "%d missing", missing);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Empty cells: the game shows the first language's text there.");
    }
}

void StringsPanel::drawGrid(StringSheet &sheet, float height, ImFont *mono)
{
    const int languages = sheet.languageCount();
    const ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg;
    if (!ImGui::BeginTable("strings", 1 + languages, flags, {0, height}))
        return;
    ImGui::TableSetupScrollFreeze(1, 1);
    ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 12);
    for (int l = 0; l < languages; l++)
        ImGui::TableSetupColumn(sheet.table().languages[size_t(l)].c_str(), ImGuiTableColumnFlags_WidthFixed,
                                ImGui::GetFontSize() * 14);
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    for (int c = 0; c <= languages; c++)
    {
        ImGui::TableSetColumnIndex(c);
        ImGui::PushID(c);
        ImGui::TableHeader(ImGui::TableGetColumnName(c));
        if (c == 1 && ImGui::IsItemHovered())
            ImGui::SetTooltip("The first language: the game's default, and the text an empty cell shows.");
        if (c > 0 && ImGui::BeginPopupContextItem("language"))
        {
            ImGui::BeginDisabled(languages <= 1);
            if (ImGui::MenuItem("Remove language"))
                sheet.removeLanguage(c - 1);
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }

    std::vector<int> rows;
    for (int r = 0; r < sheet.rowCount(); r++)
        if (shown(sheet, r))
            rows.push_back(r);
    ImGuiListClipper clipper;
    clipper.Begin(int(rows.size()));
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
        {
            const int r = rows[size_t(i)];
            ImGui::TableNextRow();
            ImGui::PushID(r);
            ImGui::TableSetColumnIndex(0);
            const std::string key = sheet.table().rows[size_t(r)].key; // a copy: the menu may change the row
            ImGui::PushFont(mono, 0.0f);
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(key.c_str(), selected_ == r, ImGuiSelectableFlags_AllowOverlap))
                selected_ = r;
            ImGui::PopFont();
            if (ImGui::BeginPopupContextItem("key"))
            {
                selected_ = r;
                if (ImGui::MenuItem("Rename..."))
                {
                    naming_ = Naming::RenameKey;
                    namingRow_ = r;
                    name_ = key;
                }
                if (ImGui::MenuItem("Remove"))
                {
                    sheet.removeKey(r);
                    selected_ = -1;
                }
                ImGui::EndPopup();
            }
            if (r >= sheet.rowCount()) // removed just now
            {
                ImGui::PopID();
                continue;
            }
            for (int l = 0; l < languages; l++)
            {
                ImGui::TableSetColumnIndex(1 + l);
                ImGui::PushID(l);
                std::string text = sheet.text(r, l);
                const std::string problem = fontProblem(text);
                if (!problem.empty())
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, (monitor_style::ERR & 0x00FFFFFFu) | 0x50000000u);
                else if (text.empty())
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, (monitor_style::WARN & 0x00FFFFFFu) | 0x30000000u);
                // An empty cell's hint is what the game shows there: the first language's text.
                const std::string hint = l > 0 ? sheet.text(r, 0) : std::string("(empty)");
                ImGui::PushStyleColor(ImGuiCol_FrameBg, 0);
                if (cellInput("##cell", text, hint.c_str()))
                    sheet.setText(r, l, text);
                ImGui::PopStyleColor();
                if (ImGui::IsItemActivated())
                    selected_ = r;
                if (!problem.empty() && ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", problem.c_str());
                ImGui::PopID();
            }
            ImGui::PopID();
        }
    ImGui::EndTable();
}

void StringsPanel::drawSelectedRow(StringSheet &sheet)
{
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(colour(monitor_style::MUTED), "%s", sheet.table().rows[size_t(selected_)].key.c_str());
    const float height = ImGui::GetTextLineHeight() * 3 + ImGui::GetStyle().FramePadding.y * 2;
    for (int l = 0; l < sheet.languageCount(); l++)
    {
        ImGui::PushID(l);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(sheet.table().languages[size_t(l)].c_str());
        std::string text = sheet.text(selected_, l);
        if (cellInput("##long", text, nullptr, true, height))
            sheet.setText(selected_, l, text);
        ImGui::PopID();
    }
}

void StringsPanel::drawNameDialog(StringSheet &sheet, Request &request)
{
    static const char *POPUP = "Name##strings";
    if (naming_ != Naming::None && !namingOpened_)
    {
        ImGui::OpenPopup(POPUP);
        namingOpened_ = true;
    }
    if (!ImGui::BeginPopup(POPUP))
    {
        naming_ = Naming::None;
        namingOpened_ = false;
        return;
    }
    const bool language = naming_ == Naming::AddLanguage;
    ImGui::TextUnformatted(naming_ == Naming::AddKey      ? "New key"
                           : naming_ == Naming::RenameKey ? "Rename key"
                                                          : "New language");
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    const bool enter = textInput("##name", name_, ImGuiInputTextFlags_EnterReturnsTrue,
                                 language ? "fr, de, pt_BR" : "MENU_START");
    const std::string problem = language ? sheet.languageProblem(name_)
                                         : sheet.keyProblem(name_, naming_ == Naming::RenameKey ? namingRow_ : -1);
    if (!name_.empty() && !problem.empty())
        ImGui::TextColored(colour(monitor_style::ERR), "%s", problem.c_str());
    if (naming_ == Naming::RenameKey)
        ImGui::TextColored(colour(monitor_style::MUTED), "Labels in the game's scenes follow (an undo here\n"
                                                         "renames the table only).");
    ImGui::BeginDisabled(!problem.empty());
    const bool ok = ImGui::Button("OK") || (enter && problem.empty());
    ImGui::EndDisabled();
    if (ok && problem.empty())
    {
        if (naming_ == Naming::AddKey)
            selected_ = sheet.addKey(name_);
        else if (naming_ == Naming::AddLanguage)
            sheet.addLanguage(name_);
        else if (name_ != sheet.table().rows[size_t(namingRow_)].key)
        {
            request.renamedFrom = sheet.table().rows[size_t(namingRow_)].key;
            request.renamedTo = name_;
            sheet.renameKey(namingRow_, name_);
        }
        naming_ = Naming::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        naming_ = Naming::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
