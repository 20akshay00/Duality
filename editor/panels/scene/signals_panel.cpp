#include "editor/panels/scene/signals_panel.h"

#include "editor/widgets/text_input.h"
#include "editor/document/value_edits/connect_signal_command.h"
#include "editor/document/value_edits/disconnect_signal_command.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/widgets/panel_focus.h"
#include "editor/project/node_types/signal_connections.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include <algorithm>
#include <cmath>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

std::string field(const OrderedJson &o, const char *key)
{
    return o.is_object() && o.contains(key) && o[key].is_string() ? o[key].get<std::string>() : "";
}

// A node's type as its signals and methods come from it: an instance's is its scene root's.
std::string typeOf(const SceneDocument &doc, int node, const SceneTextSource &sources)
{
    return resolveNodeValues(doc.file(), node, "", sources).type;
}

int depthOf(const SceneDocument &doc, int node)
{
    int depth = 0;
    for (int p = doc.parentOf(node); p >= 0; p = doc.parentOf(p))
        ++depth;
    return depth;
}

// The node a connection path names ("." the root).
int nodeOf(const SceneDocument &doc, const std::string &path) { return doc.nodeAtPath(path == "." ? "" : path); }

bool isIdentifier(const std::string &s)
{
    if (s.empty() || std::isdigit(static_cast<unsigned char>(s[0])))
        return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

} // namespace

std::optional<SignalsPanelOpen> SignalsPanel::draw(SceneDocument *doc, const TypeCatalog &catalog,
                                                   const SceneTextSource &sources)
{
    open_.reset();
    if (!ImGui::Begin(WINDOW_ID)) // hidden (another tab of its dock, or collapsed): nothing to work out
    {
        ImGui::End();
        return std::nullopt;
    }
    if (!doc || doc->selected < 0 || !doc->selectedInner.empty())
    {
        ImGui::TextDisabled(doc && !doc->selectedInner.empty() ? "A node inside an instance: connect its signals in its own scene."
                                                               : "Select a node to see its signals.");
        outlineFocusedPanel();
        ImGui::End();
        return std::nullopt;
    }
    const int node = doc->selected;
    const std::string path = doc->nodePath(node);
    const std::string type = typeOf(*doc, node, sources);
    ImGui::TextUnformatted(doc->nodeName(node).c_str());
    ImGui::SameLine();
    ImGui::TextColored(colour(monitor_style::MUTED), "%s", type.c_str());
    ImGui::Separator();

    std::optional<int> disconnect;
    const std::vector<CatalogMember> signals = allSignals(catalog, type);
    if (signals.empty())
        ImGui::TextDisabled("%s has no signals.", type.empty() ? "This node" : type.c_str());
    const float buttonsWidth = ImGui::CalcTextSize("code").x + ImGui::CalcTextSize("x").x +
                               4 * ImGui::GetStyle().FramePadding.x + 2 * ImGui::GetStyle().ItemSpacing.x;
    for (const CatalogMember &s : signals)
    {
        ImGui::PushID(s.name.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(colour(monitor_style::BOTTOM), "%s", s.name.c_str());
        ImGui::SameLine(0, 0);
        ImGui::TextColored(colour(monitor_style::MUTED), "%s", s.type.c_str());
        if (!s.summary.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%s", s.summary.c_str());
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("Connect").x - 2 * ImGui::GetStyle().FramePadding.x);
        if (ImGui::SmallButton("Connect"))
        {
            connectOpening_ = true;
            fromPath_ = connectionNodePath(path);
            signal_ = s.name;
            signalArgs_ = s.type;
            target_ = 0; // the root: where a scene's script usually is
            method_ = "on" + std::string(1, char(std::toupper(static_cast<unsigned char>(s.name[0])))) + s.name.substr(1);
        }
        for (int i : connectionsFrom(doc->file(), path, s.name))
        {
            const OrderedJson &c = doc->file().connections[size_t(i)].value;
            ImGui::PushID(i);
            ImGui::Indent();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("-> %s :: %s", field(c, "to").c_str(), field(c, "method").c_str());
            ImGui::SameLine(ImGui::GetContentRegionMax().x - buttonsWidth);
            const int to = nodeOf(*doc, field(c, "to"));
            const CatalogType *target = to >= 0 ? catalog.find(typeOf(*doc, to, sources)) : nullptr;
            ImGui::BeginDisabled(!target || target->file.empty());
            if (ImGui::SmallButton("code") && target)
                open_ = SignalsPanelOpen{target->file, std::max(target->line, 1)};
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip(target && !target->file.empty() ? "Open %s" : "%s has no source file of the game's",
                                     target ? target->file.c_str() : "The target");
            ImGui::SameLine();
            if (ImGui::SmallButton("x"))
                disconnect = i;
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("Disconnect");
            ImGui::Unindent();
            ImGui::PopID();
        }
        ImGui::PopID();
    }

    // Who calls this node's methods.
    const std::vector<int> incoming = connectionsTo(doc->file(), path);
    if (!incoming.empty())
    {
        ImGui::Spacing();
        ImGui::SeparatorText("Incoming");
        for (int i : incoming)
        {
            const OrderedJson &c = doc->file().connections[size_t(i)].value;
            ImGui::TextColored(colour(monitor_style::MUTED), "%s . %s -> %s", field(c, "from").c_str(),
                               field(c, "signal").c_str(), field(c, "method").c_str());
        }
    }
    if (disconnect)
        doc->execute(std::make_unique<DisconnectSignalCommand>(*disconnect));

    drawConnectDialog(*doc, catalog, sources);
    outlineFocusedPanel();
    ImGui::End();
    return open_;
}

void SignalsPanel::drawConnectDialog(SceneDocument &doc, const TypeCatalog &catalog, const SceneTextSource &sources)
{
    const char *POPUP = "Connect a signal";
    if (connectOpening_)
    {
        ImGui::OpenPopup(POPUP);
        connectOpening_ = false;
    }
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.15f},
                            ImGuiCond_Appearing, {0.5f, 0.0f});
    ImGui::SetNextWindowSize({ImGui::GetFontSize() * 40, 0});
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::Text("%s . %s%s", fromPath_.c_str(), signal_.c_str(), signalArgs_.c_str());
    ImGui::Spacing();

    // The target: any node of this scene, indented as the tree.
    ImGui::TextUnformatted("Call a method on");
    ImGui::BeginChild("##targets", {0, ImGui::GetTextLineHeightWithSpacing() * 8}, ImGuiChildFlags_Borders);
    for (int i = 0; i < doc.nodeCount(); ++i)
    {
        ImGui::PushID(i);
        ImGui::Indent(float(depthOf(doc, i)) * ImGui::GetFontSize());
        const std::string label = doc.nodeName(i) + "  (" + typeOf(doc, i, sources) + ")";
        if (ImGui::Selectable(label.c_str(), target_ == i))
            target_ = i;
        ImGui::Unindent(float(depthOf(doc, i)) * ImGui::GetFontSize());
        ImGui::PopID();
    }
    ImGui::EndChild();

    const std::string targetType = target_ >= 0 && target_ < doc.nodeCount() ? typeOf(doc, target_, sources) : "";
    const std::vector<CatalogMember> fitting = methodsFitting(catalog, targetType, signalArgs_);
    ImGui::Spacing();
    ImGui::TextUnformatted("Method");
    ImGui::SetNextItemWidth(-1);
    textInput("##method", method_);
    for (const CatalogMember &m : fitting)
    {
        if (ImGui::SmallButton(m.name.c_str()))
            method_ = m.name;
        ImGui::SameLine();
    }
    ImGui::NewLine();
    if (fitting.empty())
        ImGui::TextDisabled("%s has no method taking %s yet.", targetType.c_str(), signalArgs_.c_str());

    // A method the class doesn't have: its stub, to paste into the class.
    const bool exists = std::any_of(fitting.begin(), fitting.end(), [&](const CatalogMember &m) { return m.name == method_; });
    const CatalogType *target = catalog.find(targetType);
    if (!exists && isIdentifier(method_))
    {
        ImGui::Spacing();
        ImGui::TextColored(colour(monitor_style::WARN), "%s has no method %s: add it to the class (public).",
                           targetType.c_str(), method_.c_str());
        const std::string stub = methodStub(method_, signalArgs_);
        ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::MUTED));
        ImGui::TextUnformatted(stub.c_str());
        ImGui::PopStyleColor();
        if (ImGui::SmallButton("Copy the stub"))
            ImGui::SetClipboardText(stub.c_str());
        if (target && !target->file.empty())
        {
            ImGui::SameLine();
            if (ImGui::SmallButton(("Open " + target->file).c_str()))
                open_ = SignalsPanelOpen{target->file, std::max(target->line, 1)};
        }
    }

    ImGui::Spacing();
    const bool can = target_ >= 0 && isIdentifier(method_);
    ImGui::BeginDisabled(!can);
    if (ImGui::Button("Connect"))
    {
        doc.execute(std::make_unique<ConnectSignalCommand>(fromPath_, signal_, connectionNodePath(doc.nodePath(target_)), method_));
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
