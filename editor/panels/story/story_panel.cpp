#include "editor/panels/story/story_panel.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/panels/story/ink_language.h"
#include "editor/widgets/editor_checkbox.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/text_input.h"

#include "imgui_internal.h" // NavWindow: whether the text has the keyboard

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

std::string readFile(const std::string &path)
{
    std::ifstream file(utf8Path(path), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

// The editor's text with Windows line ends dropped: the widget keeps '\r' as a character.
std::string withoutCarriageReturns(std::string text)
{
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    return text;
}

const char *kindName(StoryVariable::Kind kind)
{
    switch (kind)
    {
    case StoryVariable::Kind::Int: return "int";
    case StoryVariable::Kind::Bool: return "bool";
    case StoryVariable::Kind::String: return "string";
    default: return "";
    }
}

} // namespace

StoryPanel::StoryPanel()
{
    text_.SetLanguageDefinition(inkLanguage());
    text_.SetPalette(inkPalette());
    text_.SetShowWhitespaces(false);
    text_.SetTabSize(4);
}

void StoryPanel::open(const std::string &projectFolder, const std::string &story)
{
    if (story == story_ && projectFolder == folder_)
        return;
    std::string ignored;
    save(ignored); // the story shown before
    folder_ = projectFolder;
    story_ = story;
    savedText_ = withoutCarriageReturns(readFile(path()));
    text_.SetText(savedText_);
    text_.SetErrorMarkers({});
    dirty_ = changedOutside_ = false;
    play_.load(story, {}, "");
    outline_ = {};
    knot_.clear();
    edits_.clear();
    shownEntries_ = 0;
    compile_ = Compile::Running;
}

void StoryPanel::close()
{
    std::string ignored;
    save(ignored);
    story_.clear();
    play_.load("", {}, "");
    textFocused_ = false;
}

bool StoryPanel::save(std::string &error)
{
    if (story_.empty() || !dirty_)
        return true;
    std::string text = text_.GetText();
    std::ofstream file(utf8Path(path()), std::ios::binary | std::ios::trunc);
    if (!(file << text) || !(file.flush()))
    {
        error = path() + ": can't write it";
        return false;
    }
    savedText_ = std::move(text);
    dirty_ = changedOutside_ = false;
    return true;
}

void StoryPanel::goToLine(int line)
{
    text_.SetCursorPosition(TextEditor::Coordinates(std::max(line, 1) - 1, 0));
    ImGui::SetWindowFocus(WINDOW_ID);
}

void StoryPanel::compiled(const StoryCompileResult &result)
{
    if (result.story != story_)
        return;
    // A change made outside: read in, unless the panel has unsaved text of its own.
    const std::string disk = withoutCarriageReturns(readFile(path()));
    if (disk != savedText_)
    {
        if (dirty_)
            changedOutside_ = true;
        else
        {
            text_.SetText(disk);
            savedText_ = disk;
        }
    }
    errors_ = warnings_ = 0;
    TextEditor::ErrorMarkers markers;
    const std::string file = "dialogue/" + story_ + ".ink";
    for (const BuildProblem &p : result.problems)
    {
        (p.error ? errors_ : warnings_)++;
        if (p.file == file && p.line > 0)
        {
            std::string &m = markers[p.line];
            m += (m.empty() ? "" : "\n") + std::string(p.error ? "error: " : "warning: ") + p.message;
        }
    }
    text_.SetErrorMarkers(markers);
    if (!result.ok)
    {
        compile_ = Compile::Failed; // the last good play-through stays, to go on reading
        return;
    }
    compile_ = Compile::Ok;
    std::string error;
    if (std::optional<StoryOutline> outline = readStoryOutline(readFile(result.jsonPath), error))
        outline_ = std::move(*outline);
    const std::string bin = readFile(result.binPath);
    bool knotKnown = knot_.empty();
    for (const std::string &k : outline_.knots)
        knotKnown = knotKnown || k == knot_;
    if (!knotKnown)
        knot_.clear(); // renamed or removed
    items_.load(folder_ + "/data/items.json"); // its problems are the build's (Project Settings > Data)
    flags_.load(folder_ + "/data/flags.json");
    play_.load(story_, std::vector<uint8_t>(bin.begin(), bin.end()), knot_);
    edits_.clear();
    shownEntries_ = 0;
}

StoryPanel::Request StoryPanel::draw(ImFont *mono)
{
    Request request;
    textFocused_ = false;
    if (story_.empty())
        return request;
    bool open = true;
    const std::string title = "Story: " + story_ + (dirty_ ? " *" : "") + WINDOW_ID;
    if (ImGui::Begin(title.c_str(), &open))
    {
        drawToolbar(request);
        if (ImGui::BeginTable("story", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::PushFont(mono, 0.0f);
            text_.Render("ink text");
            ImGui::PopFont();
            if (text_.IsTextChanged())
                dirty_ = text_.GetText() != savedText_;
            // The widget is a child window ("Story.../ink text_..."): focused, it owns the keys
            // (Ctrl+Z is its undo).
            const ImGuiWindow *focused = ImGui::GetCurrentContext()->NavWindow;
            textFocused_ = focused && std::strstr(focused->Name, "/ink text") != nullptr;

            // Typed characters: SDL3 sends them only while text input is started, and ImGui's SDL3
            // backend starts it only for this flag (reset every frame; ImGui's own text fields set
            // it). The widget sets the older io.WantTextInput, which the backend never reads, so
            // without this Backspace works but no letter arrives.
            if (textFocused_)
                ImGui::GetCurrentContext()->PlatformImeData.WantTextInput = true;

            if (textFocused_ && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))
            {
                if (!save(request.saveError) && request.saveError.empty())
                    request.saveError = path() + ": can't write it";
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::BeginChild("play");
            drawPlay();
            ImGui::EndChild();
            ImGui::EndTable();
        }
    }
    ImGui::End();
    if (!open)
    {
        if (!save(request.saveError) && request.saveError.empty())
            request.saveError = path() + ": can't write it";
        close();
    }
    request.line = text_.GetCursorPosition().mLine + 1;
    return request;
}

void StoryPanel::drawToolbar(Request &request)
{
    ImGui::BeginDisabled(!dirty_);
    if (ImGui::Button("Save"))
        save(request.saveError);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Ctrl+S in the text. The story compiles again and plays from the start.");
    ImGui::EndDisabled();
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (ImGui::Button("Open in code editor"))
        request.openInCodeEditor = true;
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Start at");
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::SetNextItemWidth(editor_metrics::scaled(160));
    if (ImGui::BeginCombo("##knot", knot_.empty() ? "the beginning" : knot_.c_str()))
    {
        if (ImGui::Selectable("the beginning", knot_.empty()))
        {
            knot_.clear();
            play_.restart(knot_);
        }
        for (const std::string &k : outline_.knots)
            if (ImGui::Selectable(k.c_str(), k == knot_))
            {
                knot_ = k;
                play_.restart(knot_);
            }
        ImGui::EndCombo();
    }
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginDisabled(!play_.loaded());
    if (ImGui::Button("Restart"))
    {
        play_.restart(knot_);
        shownEntries_ = 0;
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginDisabled(!play_.canStepBack());
    if (ImGui::Button("Step back"))
        play_.stepBack();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Puts the story back to before the last choice, variables, bag and flags included");
    ImGui::EndDisabled();

    ImGui::SameLine(0, editor_metrics::betweenGroups());
    if (changedOutside_)
        ImGui::TextColored(colour(monitor_style::WARN), "Changed outside too: Save keeps this text");
    else if (dirty_)
        ImGui::TextColored(colour(monitor_style::MUTED), "Unsaved: plays the saved version");
    else
        switch (compile_)
        {
        case Compile::Running: ImGui::TextColored(colour(monitor_style::MUTED), "Compiling..."); break;
        case Compile::Ok:
            if (warnings_)
                ImGui::TextColored(colour(monitor_style::WARN), "Compiled, %d warning%s", warnings_,
                                   warnings_ == 1 ? "" : "s");
            else
                ImGui::TextColored(colour(monitor_style::OK), "Compiled");
            break;
        case Compile::Failed:
            ImGui::TextColored(colour(monitor_style::ERR), "%d error%s%s", errors_, errors_ == 1 ? "" : "s",
                               play_.loaded() ? ": playing the last version that compiled" : "");
            break;
        }
}

void StoryPanel::drawPlay()
{
    if (!play_.loaded())
    {
        ImGui::TextColored(colour(monitor_style::MUTED), compile_ == Compile::Running
                                                             ? "The story plays here once it compiles."
                                                             : "Nothing to play until the story compiles.");
        return;
    }
    // The transcript and the choices scroll; variables and limits sit below, at their own height.
    const float rows = float(outline_.variables.size()) + 3.5f;
    const float below = std::min(ImGui::GetFrameHeightWithSpacing() * rows, ImGui::GetContentRegionAvail().y * 0.5f);
    ImGui::BeginChild("transcript", {0, -below});
    for (const StoryPlaythrough::Entry &e : play_.transcript())
    {
        if (e.chosen)
        {
            ImGui::Dummy({0, editor_metrics::inGroup()});
            ImGui::TextColored(colour(monitor_style::TOP), "> %s", e.text.c_str());
            ImGui::Dummy({0, editor_metrics::inGroup()});
            continue;
        }
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(e.text.c_str());
        ImGui::PopTextWrapPos();
        if (!e.tags.empty())
        {
            std::string tags;
            for (const std::string &t : e.tags)
                tags += (tags.empty() ? "#" : "  #") + t;
            ImGui::TextColored(colour(monitor_style::OK), "%s", tags.c_str());
        }
    }
    ImGui::Dummy({0, editor_metrics::betweenGroups()});
    for (int i = 0; i < int(play_.choices().size()); i++)
    {
        ImGui::PushID(i);
        const std::string label = std::to_string(i + 1) + ". " + play_.choices()[size_t(i)];
        if (ImGui::Button(label.c_str()))
            play_.choose(i);
        ImGui::PopID();
    }
    if (!play_.error().empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(colour(monitor_style::ERR), "Stopped: %s", play_.error().c_str());
        ImGui::PopTextWrapPos();
    }
    else if (play_.ended())
        ImGui::TextColored(colour(monitor_style::MUTED), "The end. (Restart plays it again.)");
    if (play_.transcript().size() != shownEntries_)
    {
        shownEntries_ = play_.transcript().size();
        ImGui::SetScrollHereY(1.0f); // the newest lines and the choices in view
    }
    ImGui::EndChild();

    ImGui::BeginChild("state");
    drawVariables();
    drawBag();
    drawFlags();
    drawLimits();
    ImGui::EndChild();
}

void StoryPanel::drawVariables()
{
    if (outline_.variables.empty())
    {
        ImGui::TextColored(colour(monitor_style::MUTED), "No variables (ink VAR).");
        return;
    }
    if (!ImGui::BeginTable("variables", 3, ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableSetupColumn("kind", ImGuiTableColumnFlags_WidthFixed);
    for (const StoryVariable &v : outline_.variables)
    {
        ImGui::PushID(v.name.c_str());
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(v.name.c_str());
        ImGui::TableSetColumnIndex(1);
        if (v.kind == StoryVariable::Kind::Bool)
        {
            bool value = play_.valueText(v) == "true";
            if (editor_checkbox::draw("##value", &value))
                play_.setValue(v, value ? "true" : "false");
        }
        else if (v.kind == StoryVariable::Kind::Other)
            ImGui::TextColored(colour(monitor_style::FAINT), "a float, list or divert: not shown");
        else
        {
            // The field shows the story's value, except while it is being typed in; Enter or a click
            // elsewhere sets it (text that doesn't suit the kind is dropped).
            const auto editing = edits_.find(v.name);
            std::string text = editing != edits_.end() ? editing->second : play_.valueText(v);
            ImGui::SetNextItemWidth(-1);
            const bool entered = textInput("##value", text, ImGuiInputTextFlags_EnterReturnsTrue);
            if (entered || ImGui::IsItemDeactivatedAfterEdit())
            {
                play_.setValue(v, text);
                edits_.erase(v.name);
            }
            else if (ImGui::IsItemActive())
                edits_[v.name] = text;
            else
                edits_.erase(v.name);
        }
        ImGui::TableSetColumnIndex(2);
        ImGui::TextColored(colour(monitor_style::FAINT), "%s", kindName(v.kind));
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void StoryPanel::drawBag()
{
    // The scratch bag the story's item functions use (give_item, has_item): kept by Restart, so a
    // writer can hold an item and play from the top.
    if (items::kindCount() == 0)
        return;
    int kinds = 0;
    for (int i = 0; i < items::kindCount(); i++)
        kinds += play_.itemCount(items::kindAt(i)) > 0;
    char header[96];
    std::snprintf(header, sizeof header, "Bag  \xC2\xB7  %d kind%s of item###bag", kinds, kinds == 1 ? "" : "s");
    if (!ImGui::CollapsingHeader(header))
        return;
    if (ImGui::Button("Empty"))
        play_.emptyBag();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Takes every item out. Restart keeps the bag; Step back undoes the story's gives and takes.");
    if (!ImGui::BeginTable("bag", 2, ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("item", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("count", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    for (int i = 0; i < items::kindCount(); i++)
    {
        const ItemDef &item = items::kindAt(i);
        ImGui::PushID(item.id);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        const int count = play_.itemCount(item);
        ImGui::TextColored(colour(count > 0 ? monitor_style::INK : monitor_style::MUTED), "%s", item.id);
        ImGui::TableSetColumnIndex(1);
        int edited = count;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputInt("##count", &edited) && edited != count)
            play_.setItemCount(item, edited < 0 ? 0 : edited);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void StoryPanel::drawFlags()
{
    // The scratch flags the story's flag functions use (get_flag, set_flag, add_flag): kept by
    // Restart, so a writer can beat the boss and play from the top.
    if (flags::count() == 0)
        return;
    int changed = 0;
    for (int i = 0; i < flags::count(); i++)
        changed += play_.flagValue(flags::at(i)) != flags::at(i).start;
    char header[96];
    std::snprintf(header, sizeof header, "Flags  \xC2\xB7  %d changed###flags", changed);
    if (!ImGui::CollapsingHeader(header))
        return;
    if (ImGui::Button("Reset"))
        play_.resetFlags();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Puts every flag back to its start (data/flags.json). Restart keeps the flags; Step back "
                          "undoes the story's sets.");
    if (!ImGui::BeginTable("flags", 2, ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("flag", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    for (int i = 0; i < flags::count(); i++)
    {
        const FlagDef &flag = flags::at(i);
        ImGui::PushID(flag.id);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        const int value = int(play_.flagValue(flag));
        ImGui::TextColored(colour(value != flag.start ? monitor_style::INK : monitor_style::MUTED), "%s", flag.id);
        ImGui::TableSetColumnIndex(1);
        int edited = value;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputInt("##value", &edited) && edited != value)
            play_.setFlagValue(flag, edited);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void StoryPanel::drawLimits()
{
    // The game's DL_INK_* limits: one that fills up stops the game. Folded, the header names the
    // fullest (by its peak share).
    const std::vector<StoryPlaythrough::LimitRow> rows = play_.limits();
    if (rows.empty())
        return;
    auto share = [](const StoryPlaythrough::LimitRow &r) { return r.capacity > 0 ? float(r.peak) / float(r.capacity) : 0.0f; };
    auto shortName = [](const char *setting) {
        return setting + (std::string(setting).rfind("DL_INK_", 0) == 0 ? 7 : 0);
    };
    const StoryPlaythrough::LimitRow &fullest =
        *std::max_element(rows.begin(), rows.end(), [&](const auto &a, const auto &b) { return share(a) < share(b); });
    char header[128];
    std::snprintf(header, sizeof header, "Ink limits  \xC2\xB7  fullest: %s %d/%d###limits", shortName(fullest.setting),
                  fullest.peak, fullest.capacity);
    ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::fillColour(fullest.peak, fullest.capacity)));
    const bool open = ImGui::CollapsingHeader(header);
    ImGui::PopStyleColor();
    if (!open)
        return;
    if (!ImGui::BeginTable("limits", 5, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
        return;
    ImGui::TableSetupColumn("Limit (project setting)");
    ImGui::TableSetupColumn("Peak");
    ImGui::TableSetupColumn("Now");
    ImGui::TableSetupColumn("Capacity");
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();
    for (const StoryPlaythrough::LimitRow &r : rows)
    {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(r.setting);
        ImGui::TableSetColumnIndex(1);
        ImGui::TextColored(colour(monitor_style::fillColour(r.peak, r.capacity)), "%d", r.peak);
        ImGui::TableSetColumnIndex(2);
        ImGui::Text("%d", r.now);
        ImGui::TableSetColumnIndex(3);
        ImGui::TextColored(colour(monitor_style::MUTED), "%d", r.capacity);
        ImGui::TableSetColumnIndex(4);
        // The peak's share of the capacity as a bar.
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetTextLineHeight() * 0.5f;
        const ImVec2 top{at.x, at.y + h * 0.5f};
        ImDrawList *draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(top, {top.x + w, top.y + h}, monitor_style::SUNK);
        draw->AddRectFilled(top, {top.x + w * std::min(share(r), 1.0f), top.y + h},
                            monitor_style::fillColour(r.peak, r.capacity));
        ImGui::Dummy({w, ImGui::GetTextLineHeight()});
    }
    ImGui::EndTable();
}
