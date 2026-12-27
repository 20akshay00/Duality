#include "editor/widgets/screen_plan_editor.h"
#include "editor/panels/project_settings_window.h"

#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/text_input.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "imgui_internal.h" // GetActiveID: a name field being typed in keeps its text

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// The file's text, or nullopt if there is no such file.
std::optional<std::string> readText(const std::string &path)
{
    std::ifstream in(utf8Path(path), std::ios::binary);
    if (!in)
        return std::nullopt;
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

bool writeText(const std::string &path, const std::string &text)
{
    std::ofstream out(utf8Path(path), std::ios::binary);
    out << text;
    return bool(out);
}

// A label column cell with its explanation as a tooltip.
void label(const char *text, const char *help)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    if (help && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", help);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
}

// A text field that reports a change when it is left or Enter is pressed.
bool field(const char *id, std::string &text, const char *hint = nullptr)
{
    textInput(id, text, 0, hint);
    return ImGui::IsItemDeactivatedAfterEdit();
}

const InputActionBinding *builtIn(const std::string &name)
{
    for (const InputActionBinding &b : builtInInputActions())
        if (b.name == name)
            return &b;
    return nullptr;
}

void problems(const std::vector<std::string> &lines)
{
    for (const std::string &l : lines)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::ERR));
        ImGui::TextWrapped("%s", l.c_str());
        ImGui::PopStyleColor();
    }
}

} // namespace

void ProjectSettingsWindow::open(const std::string &projectFolder)
{
    open_ = true;
    folder_ = projectFolder;
    projectError_.clear();
    inputError_.clear();
    actionProblem_.clear();
    newAction_.clear();

    std::vector<std::string> errors;
    const std::optional<std::string> projectText = readText(folder_ + "/project.json");
    if (!projectText || !readProjectFile(*projectText, project_, errors))
        projectError_ = "project.json: " + (projectText ? errors.front() : std::string("can't be read"));
    project_.collisionLayers.resize(MAX_LAYER_NAMES);
    project_.meshLayers.resize(MAX_LAYER_NAMES);
    savedProject_ = project_;

    errors.clear();
    input_ = InputMapFile{};
    if (const std::optional<std::string> inputText = readText(folder_ + "/input.json"))
        if (!readInputMapFile(*inputText, input_, errors, projectLimit(project_, "inputActions")))
            inputError_ = "input.json: " + errors.front();
    actionNames_.clear();
    limitDrafts_.clear();
    limitProblem_.clear();
    data_.open(folder_);
    ImGui::SetWindowFocus("Project Settings");
}

bool ProjectSettingsWindow::draw(const std::vector<std::string> &sceneNames,
                                 const std::vector<std::string> &singleScenes, OutputLog &log)
{
    if (!open_)
        return false;
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    const float font = ImGui::GetFontSize();
    ImGui::SetNextWindowSize({std::min(font * 52, vp->WorkSize.x * 0.9f), std::min(font * 36, vp->WorkSize.y * 0.8f)},
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f},
                            ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    bool saved = false;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, ImGui::GetStyle().PopupBorderSize); // floating: an edge
    const bool shown = ImGui::Begin("Project Settings", &open_, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleVar();
    if (shown)
    {
        if (ImGui::BeginTabBar("##tabs"))
        {
            if (ImGui::BeginTabItem("General"))
            {
                saved |= drawGeneral(sceneNames, singleScenes, log);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Collision layers"))
            {
                saved |= drawLayerNames(project_.collisionLayers,
                                        "Names for the bits of a collision object's layer and mask. The inspector shows "
                                        "them; game code uses the bits.",
                                        log);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Mesh layers"))
            {
                saved |= drawLayerNames(project_.meshLayers,
                                        "Names for the bits of a mesh's layers and a light's cull mask: a light lights "
                                        "the meshes that share a layer with it. The inspector shows them; game code uses "
                                        "the bits.",
                                        log);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Screen plan"))
            {
                saved |= drawScreenPlan(log);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Input map"))
            {
                drawInputMap(log);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Data"))
            {
                data_.draw(log);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Engine limits"))
            {
                saved |= drawEngineLimits(log);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
    return saved;
}

// --- General -------------------------------------------------------------------------------------

bool ProjectSettingsWindow::drawGeneral(const std::vector<std::string> &sceneNames,
                                        const std::vector<std::string> &singleScenes, OutputLog &log)
{
    if (!projectError_.empty())
    {
        problems({projectError_, "Fix it in a text editor, then open this window again."});
        return false;
    }
    bool changed = false;
    if (ImGui::BeginTable("##general", 2, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        label("Name", "The ROM's file name (NAME.nds) and the save folder's.\nLower-case letters, digits, '_' and '-'.\n"
                      "Saves made under the old name stay in the old folder.");
        changed |= field("##name", project_.name);
        label("Title", "The first line in the DS menu.");
        changed |= field("##title", project_.title);
        label("Subtitle", "The DS menu's second line (optional).");
        changed |= field("##subtitle", project_.subtitle, "optional");
        label("Author", "The DS menu's last line (optional).");
        changed |= field("##author", project_.author, "optional");
        label("Start scene", "The scene the game starts in. `run SCENE` and `build START_SCENE=...` start in another.");
        const std::string shown = project_.startScene.empty() ? "(the only scene)" : project_.startScene;
        if (ImGui::BeginCombo("##start", shown.c_str()))
        {
            if (sceneNames.size() <= 1 && ImGui::Selectable("(the only scene)", project_.startScene.empty()))
            {
                project_.startScene.clear();
                changed = true;
            }
            for (const std::string &s : sceneNames)
                if (ImGui::Selectable(s.c_str(), s == project_.startScene))
                {
                    project_.startScene = s;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        // A second start scene: only when the start scene takes one screen.
        const bool startSingle =
            std::find(singleScenes.begin(), singleScenes.end(), project_.startScene) != singleScenes.end();
        if (startSingle || !project_.startSceneOther.empty())
        {
            label("Other screen", "A one-screen scene for the other screen at start: the start scene takes one\n"
                                  "screen (its \"layout\" is Single), this one the other. Play (F5) starts both.");
            const std::string other = project_.startSceneOther.empty() ? "(nothing)" : project_.startSceneOther;
            if (ImGui::BeginCombo("##startOther", other.c_str()))
            {
                if (ImGui::Selectable("(nothing)", project_.startSceneOther.empty()))
                {
                    project_.startSceneOther.clear();
                    changed = true;
                }
                for (const std::string &s : singleScenes)
                    if (s != project_.startScene && ImGui::Selectable(s.c_str(), s == project_.startSceneOther))
                    {
                        project_.startSceneOther = s;
                        changed = true;
                    }
                ImGui::EndCombo();
            }
        }
        label("Icon", "The DS menu's icon: a 32 x 32 BMP of at most 16 colours, its path from the project folder.\n"
                      "Empty: duality's.");
        changed |= field("##icon", project_.icon, "duality's");
        label("Console", "DS: the game runs on a DS and a DSi (faster there), sized for the DS's 4 MB.\n"
                         "DSi: DSi (and 3DS) only; the program and its art, sounds and maps may use 16 MB.");
        if (ImGui::BeginCombo("##console", project_.console.c_str()))
        {
            for (const char *c : {"DS", "DSi"})
                if (ImGui::Selectable(c, project_.console == c))
                {
                    project_.console = c;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        label("Idle frames", "Skip each frame in which nothing changes on screen, which saves battery. The\n"
                             "screens keep their picture. Buttons, the stylus, tweens, animations, Timers and\n"
                             "particles wake the game by themselves. A script that changes things every frame\n"
                             "on its own calls requestFrame(). Scripts can turn it on and off with\n"
                             "setLowProcessorMode(). Best for menus and other still screens.");
        changed |= ImGui::Checkbox("##lowProcessorMode", &project_.lowProcessorMode);
        ImGui::EndTable();
    }
    std::vector<std::string> errors;
    checkProjectFile(project_, errors);
    if (!project_.icon.empty() && !std::filesystem::exists(utf8Path(folder_ + "/" + project_.icon)))
        errors.push_back("there is no " + project_.icon + " in the project folder");
    if (!errors.empty())
    {
        ImGui::Spacing();
        problems(errors);
        ImGui::TextDisabled("Not saved until fixed.");
        return false;
    }
    return changed && saveProject(log);
}

// --- Layer names ----------------------------------------------------------------------------

bool ProjectSettingsWindow::drawLayerNames(std::vector<std::string> &names, const char *help, OutputLog &log)
{
    if (!projectError_.empty())
    {
        problems({projectError_});
        return false;
    }
    ImGui::TextWrapped("%s", help);
    ImGui::Spacing();
    bool changed = false;
    if (ImGui::BeginTable("##layers", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV,
                          ImGui::GetContentRegionAvail()))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Layer", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (int i = 0; i < MAX_LAYER_NAMES; ++i)
        {
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%d", i + 1);
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%u", 1u << i);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            changed |= field("##name", names[size_t(i)], "unnamed");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    std::vector<std::string> errors;
    checkProjectFile(project_, errors);
    return changed && errors.empty() && saveProject(log);
}

// --- Screen plan -----------------------------------------------------------------------------------

bool ProjectSettingsWindow::drawScreenPlan(OutputLog &log)
{
    if (!projectError_.empty())
    {
        problems({projectError_});
        return false;
    }
    ImGui::TextWrapped("What each background layer (BG0-BG3) is for, on every scene's screens unless a scene has a "
                       "plan of its own (the canvas toolbar's Plan). Nodes name their layer by the names here.");
    ImGui::Spacing();
    // The VRAM recipe: which bank is for what (a built-in one here; a game's own is written in project.json).
    bool changed = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    if (ImGui::BeginCombo("VRAM recipe", vramRecipeLabel(project_.vramRecipe).c_str()))
    {
        for (int i = 0; i < BUILT_IN_RECIPE_COUNT; i++)
        {
            const NamedRecipe &r = builtInRecipes()[i];
            if (ImGui::Selectable(r.name, r.recipe == project_.vramRecipe) && !(r.recipe == project_.vramRecipe))
            {
                project_.vramRecipe = r.recipe;
                project_.hasVramRecipe = i != 0; // the 2D one is the default
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Which video memory bank is for what, for every scene unless a scene names its own:\n"
                             "2D (all of it for 2D), 3D (one texture bank; the 3D screen loses Image layers and half\n"
                             "its sprites), 3DBigTextures, 3DAllVram. The main engine's scene decides (docs/learning/3d.html).");
    if (!builtInRecipeName(project_.vramRecipe))
        ImGui::TextDisabled("A recipe of the game's own (project.json's \"vramRecipe\").");
    bool ownPlan = ImGui::Checkbox("A plan of the project's own (else the standard: debug text, labels, Front, Back)",
                                   &project_.hasScreenPlan);
    changed |= ownPlan;
    if (!project_.hasScreenPlan)
        project_.screenPlan = ScreenPlanSpec{};
    std::string problem;
    if (project_.hasScreenPlan)
        changed |= drawScreenPlanEditor(project_.screenPlan, project_.vramRecipe, problem);
    else
    {
        for (Engine e : {Engine::Main, Engine::Sub})
            if (problem.empty())
                problem = planProblem(toScreenPlan(project_.screenPlan), project_.vramRecipe, e);
        if (!problem.empty())
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR),
                               "The standard plan doesn't fit this recipe (%s): give the project a plan", problem.c_str());
    }
    return changed && problem.empty() && saveProject(log);
}

bool ProjectSettingsWindow::saveProject(OutputLog &log)
{
    const std::string path = folder_ + "/project.json";
    if (!writeText(path, writeProjectFile(project_)))
    {
        log.error("Couldn't write " + path);
        return false;
    }
    if (project_.name != savedProject_.name)
        log.info("The ROM is now " + project_.name + ".nds (from the next build)");
    if (project_.limits != savedProject_.limits)
        log.info("Engine limits changed: the next build compiles the engine for them (once, a few minutes)");
    savedProject_ = project_;
    log.info("Saved project.json");
    return true;
}

// --- Engine limits ---------------------------------------------------------------------------------

namespace {

// "64 KB", "1.5 KB", "300 B", "-2 KB".
std::string bytesText(long long bytes)
{
    const long long size = bytes < 0 ? -bytes : bytes;
    char text[32];
    if (size >= 1024 * 1024)
        std::snprintf(text, sizeof text, "%.1f MB", double(bytes) / (1024 * 1024));
    else if (size >= 1024 && size % 1024 == 0)
        std::snprintf(text, sizeof text, "%lld KB", bytes / 1024);
    else if (size >= 1024)
        std::snprintf(text, sizeof text, "%.1f KB", double(bytes) / 1024);
    else
        std::snprintf(text, sizeof text, "%lld B", bytes);
    return text;
}

// Memory sizes are edited in KB (their step).
int limitUnit(const EngineLimit &l) { return l.step == 1024 ? 1024 : 1; }

std::string limitValueText(const EngineLimit &l, int value)
{
    return limitUnit(l) == 1024 ? bytesText(value) : std::to_string(value);
}

constexpr int DS_STACK_BYTES = 16 * 1024;   // the ARM9's stack, in DTCM
constexpr int STACK_WARNING_BYTES = 4 * 1024; // more than this over the defaults is worth a warning

} // namespace

bool ProjectSettingsWindow::drawLimitRow(const EngineLimit &l)
{
    ImGui::PushID(l.key);
    ImGui::TableNextRow();
    const int value = projectLimit(project_, l.key);
    const bool changedFromDefault = value != l.defaultValue;

    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    if (changedFromDefault)
        ImGui::TextColored(colour(monitor_style::INK), "%s", l.label);
    else
        ImGui::TextColored(colour(monitor_style::MUTED), "%s", l.label);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s\n\nDefault %s; allowed %s to %s%s.\nproject.json: \"limits\": { \"%s\": ... } (the engine's %s)",
                          l.help, limitValueText(l, l.defaultValue).c_str(), limitValueText(l, l.minValue).c_str(),
                          limitValueText(l, l.maxValue).c_str(),
                          l.step > 1 && limitUnit(l) == 1 ? (", in steps of " + std::to_string(l.step)).c_str() : "",
                          l.key, l.macro);

    ImGui::TableNextColumn();
    const int unit = limitUnit(l);
    int &draft = limitDrafts_[l.key];
    if (ImGui::GetActiveID() != ImGui::GetID("##value"))
        draft = value / unit;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputInt("##value", &draft, 0, 0);
    bool changed = false;
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        const long long wanted = (long long)draft * unit;
        limitProblem_ = engineLimitProblem(l, wanted);
        if (limitProblem_.empty() && wanted != value)
        {
            if (wanted == l.defaultValue)
                project_.limits.erase(l.key);
            else
                project_.limits[l.key] = int(wanted);
            changed = true;
        }
    }
    if (unit == 1024)
    {
        ImGui::SameLine(0, editor_metrics::inGroup());
        ImGui::TextDisabled("KB");
    }

    // What the change costs, or that it is the default.
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    if (!changedFromDefault)
        ImGui::TextDisabled("default");
    else
    {
        const long long ram = (long long)(value - l.defaultValue) * l.ramBytes;
        const long long stack = (long long)(value - l.defaultValue) * l.stackBytes;
        std::string cost = "default " + limitValueText(l, l.defaultValue);
        if (ram != 0)
            cost += ", " + std::string(ram > 0 ? "+" : "") + bytesText(ram) + " RAM";
        if (stack != 0)
            cost += ", " + std::string(stack > 0 ? "+" : "") + bytesText(stack) + " stack";
        ImGui::TextColored(colour(monitor_style::MUTED), "%s", cost.c_str());
        ImGui::SameLine(0, editor_metrics::betweenGroups());
        if (ImGui::SmallButton("Reset"))
        {
            project_.limits.erase(l.key);
            limitProblem_.clear();
            changed = true;
        }
    }
    ImGui::PopID();
    return changed;
}

bool ProjectSettingsWindow::drawEngineLimits(OutputLog &log)
{
    if (!projectError_.empty())
    {
        problems({projectError_});
        return false;
    }
    ImGui::TextWrapped("What the engine sets aside when the game starts, so that nothing is allocated while it plays. "
                       "Past a limit the game stops with a message that names it (a few only leave things out: "
                       "hover a name). Raising one costs RAM, of which a DS has 4 MB in all. A change rebuilds the "
                       "engine for this game at its next build, once.");
    ImGui::Spacing();

    // The cost of every change together, so a hidden one still shows.
    long long ram = 0, stack = 0;
    int changedCount = 0, changedAdvanced = 0;
    for (const EngineLimit &l : engineLimits())
    {
        const int value = projectLimit(project_, l.key);
        ram += (long long)(value - l.defaultValue) * l.ramBytes;
        stack += (long long)(value - l.defaultValue) * l.stackBytes;
        if (value != l.defaultValue)
        {
            changedCount++;
            changedAdvanced += l.everyGame ? 0 : 1;
        }
    }
    if (changedCount == 0)
        ImGui::TextDisabled("Every limit has its default.");
    else
    {
        ImGui::Text("%d changed: %s%s of RAM", changedCount, ram >= 0 ? "+" : "", bytesText(ram).c_str());
        if (stack != 0)
        {
            ImGui::SameLine();
            const std::string text = ", " + std::string(stack > 0 ? "+" : "") + bytesText(stack) + " of stack (" +
                                     bytesText(DS_STACK_BYTES) + " in all)";
            if (stack > STACK_WARNING_BYTES)
                ImGui::TextColored(colour(monitor_style::WARN), "%s: a deep call may overflow it", text.c_str());
            else
                ImGui::TextUnformatted(text.c_str());
        }
    }
    ImGui::Spacing();

    bool changed = false;
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;
    auto rows = [&](const char *id, auto shown) {
        if (!ImGui::BeginTable(id, 3, flags))
            return;
        ImGui::TableSetupColumn("Limit", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 11);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Cost", ImGuiTableColumnFlags_WidthStretch);
        for (const EngineLimit &l : engineLimits())
            if (shown(l))
                changed |= drawLimitRow(l);
        ImGui::EndTable();
    };

    ImGui::SeparatorText("Memory");
    rows("##memory", [](const EngineLimit &l) { return l.everyGame; });

    ImGui::Spacing();
    const std::string advanced = changedAdvanced ? "Advanced (" + std::to_string(changedAdvanced) + " changed)###advanced"
                                                 : std::string("Advanced###advanced");
    if (ImGui::CollapsingHeader(advanced.c_str()))
    {
        const char *group = nullptr;
        for (const EngineLimit &first : engineLimits())
        {
            if (first.everyGame || (group && std::string(group) == first.group))
                continue;
            group = first.group;
            ImGui::SeparatorText(group);
            rows(group, [&](const EngineLimit &l) { return !l.everyGame && std::string(l.group) == group; });
        }
    }

    if (ImGui::CollapsingHeader("Hardware limits (fixed)"))
    {
        ImGui::TextWrapped("The DS's own limits: no setting changes them.");
        if (ImGui::BeginTable("##hardware", 3, flags))
        {
            ImGui::TableSetupColumn("Limit", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 11);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Why", ImGuiTableColumnFlags_WidthStretch);
            for (const HardwareLimit &h : hardwareLimits())
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(colour(monitor_style::MUTED), "%s", h.label);
                ImGui::TableNextColumn();
                ImGui::Text("%d", h.value);
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", h.why);
            }
            ImGui::EndTable();
        }
    }

    if (!limitProblem_.empty())
        problems({limitProblem_});
    return changed && saveProject(log);
}

// --- Input map -----------------------------------------------------------------------------------

bool ProjectSettingsWindow::drawButtonToggles(std::vector<std::string> &buttons, bool canEmpty)
{
    bool changed = false;
    const ImVec4 lit = ImGui::GetStyleColorVec4(ImGuiCol_Header);
    for (const std::string &b : inputButtonNames())
    {
        const auto at = std::find(buttons.begin(), buttons.end(), b);
        const bool bound = at != buttons.end();
        if (bound)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, lit);
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::INK));
        }
        else
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::FAINT));
        if (ImGui::SmallButton(b.c_str()))
        {
            if (!bound)
            {
                // Kept in the button order, as the file lists them.
                buttons.push_back(b);
                const std::vector<std::string> &order = inputButtonNames();
                std::sort(buttons.begin(), buttons.end(), [&](const std::string &x, const std::string &y) {
                    return std::find(order.begin(), order.end(), x) < std::find(order.begin(), order.end(), y);
                });
                changed = true;
            }
            else if (canEmpty || buttons.size() > 1)
            {
                buttons.erase(at);
                changed = true;
            }
        }
        ImGui::PopStyleColor(bound ? 2 : 1);
        if (bound && !canEmpty && buttons.size() == 1 && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("An action needs a button: bind another first.");
        ImGui::SameLine(0, editor_metrics::joined());
    }
    ImGui::NewLine();
    return changed;
}

void ProjectSettingsWindow::drawInputMap(OutputLog &log)
{
    if (!inputError_.empty())
    {
        problems({inputError_, "Fix it in a text editor, then open this window again."});
        return;
    }
    ImGui::TextWrapped("Game code asks for actions by name (input::pressed(\"jump\")); here each gets its buttons. "
                       "Renaming an action doesn't change the code that names it.");
    ImGui::Spacing();

    bool changed = false;
    int remove = -1;
    actionNames_.resize(input_.actions.size());
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit;
    if (ImGui::BeginTable("##actions", 3, flags))
    {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9);
        ImGui::TableSetupColumn("Buttons", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < input_.actions.size(); ++i)
        {
            InputActionBinding &a = input_.actions[i];
            if (builtIn(a.name))
                continue; // with the built-in ones below
            ImGui::PushID(int(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::GetActiveID() != ImGui::GetID("##name"))
                actionNames_[i] = a.name;
            if (field("##name", actionNames_[i]) && actionNames_[i] != a.name)
            {
                std::string problem = inputActionNameProblem(input_, actionNames_[i], int(i));
                if (problem.empty() && builtIn(actionNames_[i]))
                    problem = actionNames_[i] + " is built in: change its buttons below";
                actionProblem_ = problem;
                if (problem.empty())
                {
                    a.name = actionNames_[i];
                    changed = true;
                }
            }
            ImGui::TableNextColumn();
            changed |= drawButtonToggles(a.buttons, true);
            if (a.buttons.empty())
            {
                ImGui::SameLine();
                ImGui::TextColored(colour(monitor_style::WARN), "no buttons: not saved");
            }
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Remove"))
                remove = int(i);
            ImGui::PopID();
        }

        // The built-in actions: their default buttons, or the game's (an entry in input.json).
        for (const InputActionBinding &b : builtInInputActions())
        {
            ImGui::PushID(b.name.c_str());
            auto it = std::find_if(input_.actions.begin(), input_.actions.end(),
                                   [&](const InputActionBinding &a) { return a.name == b.name; });
            const bool rebound = it != input_.actions.end();
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colour(monitor_style::MUTED), "%s", b.name.c_str());
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("Built in: menus (Button, Control) use it.");
            ImGui::TableNextColumn();
            std::vector<std::string> buttons = rebound ? it->buttons : b.buttons;
            if (drawButtonToggles(buttons, false))
            {
                if (buttons == b.buttons && rebound)
                    input_.actions.erase(it); // back to the default: no entry needed
                else if (rebound)
                    it->buttons = buttons;
                else
                    input_.actions.push_back({b.name, buttons});
                changed = true;
            }
            ImGui::TableNextColumn();
            if (rebound && ImGui::SmallButton("Reset"))
            {
                input_.actions.erase(std::find_if(input_.actions.begin(), input_.actions.end(),
                                                  [&](const InputActionBinding &a) { return a.name == b.name; }));
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0)
    {
        input_.actions.erase(input_.actions.begin() + remove);
        actionNames_.clear();
        changed = true;
    }

    ImGui::Spacing();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    const bool enter = textInput("##new", newAction_, ImGuiInputTextFlags_EnterReturnsTrue, "new action");
    ImGui::SameLine();
    if ((ImGui::Button("Add") || enter) && !newAction_.empty())
    {
        actionProblem_ = inputActionNameProblem(input_, newAction_);
        if (actionProblem_.empty() && builtIn(newAction_))
            actionProblem_ = newAction_ + " is built in: change its buttons above";
        if (actionProblem_.empty())
        {
            input_.actions.push_back({newAction_, {}});
            newAction_.clear();
        }
    }
    if (!actionProblem_.empty())
        problems({actionProblem_});

    changed |= drawGestureSettings();
    if (changed)
        saveInput(log);
}

bool ProjectSettingsWindow::drawGestureSettings()
{
    ImGui::Spacing();
    ImGui::SeparatorText("Stylus gestures");
    ImGui::TextWrapped("When a touch counts as a tap, a double tap, a long press, a drag or a flick "
                       "(input::gestures(), a Control's guiInput). Code can change them with input::setGestureSettings().");
    bool changed = false;
    const input::GestureSettings defaults;
    for (const GestureSettingField &f : gestureSettingFields())
    {
        ImGui::PushID(f.key);
        double value = gestureSettingValue(input_.gestures, f);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::InputDouble(f.label, &value, 0, 0, f.seconds ? "%.2f" : "%.0f");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%s\n%s %g to %g.", f.help, f.seconds ? "Seconds," : "Whole numbers,", f.min, f.max);
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            value = value < f.min ? f.min : value > f.max ? f.max : value;
            setGestureSettingValue(input_.gestures, f, value);
            changed = true;
        }
        if (gestureSettingValue(input_.gestures, f) != gestureSettingValue(defaults, f))
        {
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset"))
            {
                setGestureSettingValue(input_.gestures, f, gestureSettingValue(defaults, f));
                changed = true;
            }
        }
        ImGui::PopID();
    }
    return changed;
}

void ProjectSettingsWindow::saveInput(OutputLog &log)
{
    // Actions without buttons stay in the window until they get one (the file can't hold them).
    InputMapFile file = input_;
    std::erase_if(file.actions, [](const InputActionBinding &a) { return a.buttons.empty(); });
    const std::string path = folder_ + "/input.json";
    if (writeInputMapFile(file) == "{}\n" && !std::filesystem::exists(utf8Path(path)))
        return; // nothing to bind or set, no file to change
    std::vector<std::string> errors;
    InputMapFile check;
    if (!readInputMapFile(writeInputMapFile(file), check, errors, projectLimit(project_, "inputActions")))
    {
        actionProblem_ = errors.front(); // too many actions
        return;
    }
    if (!writeText(path, writeInputMapFile(file)))
        log.error("Couldn't write " + path);
    else
        log.info("Saved input.json (the game gets it at its next build)");
}
