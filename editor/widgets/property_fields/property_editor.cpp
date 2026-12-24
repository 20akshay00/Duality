#include "editor/widgets/property_fields/property_editor.h"
#include "editor/widgets/editor_checkbox.h"
#include "editor/widgets/property_fields/layer_bits.h"
#include "editor/project/node_types/property_label.h"

#include "editor/widgets/text_input.h"
#include "editor/widgets/text_match.h"
#include "editor/widgets/asset_drag.h"
#include "editor/widgets/editor_metrics.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "duality/asset_pipeline/project/color_text.h"
#include "duality/asset_pipeline/strings/string_table_builder.h"

#include "imgui_internal.h" // GetActiveID

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace {

// Label's own "text" (members are the catalog's own, so the address says whose it is).
bool isLabelText(const CatalogMember &m, const TypeCatalog &catalog)
{
    const CatalogType *label = catalog.find("Label");
    return m.name == "text" && label && !label->properties.empty() && &m >= &label->properties.front() &&
           &m <= &label->properties.back();
}

// The text field's callback: its string grows (text_input.h), and Tab puts `complete` in.
struct KeyField
{
    std::string *text;
    const std::string *complete; // nullptr: nothing to complete
};
int keyFieldCallback(ImGuiInputTextCallbackData *data)
{
    auto *field = static_cast<KeyField *>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
    {
        field->text->resize(size_t(data->BufTextLen));
        data->Buf = field->text->data();
    }
    else if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion && field->complete)
    {
        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, field->complete->c_str());
    }
    return 0;
}

// fx12: a number as the engine keeps it (1/4096), written with at most 4 decimals.
OrderedJson fx12Value(double v)
{
    const double snapped = std::round(std::round(v * 4096.0) / 4096.0 * 10000.0) / 10000.0;
    if (snapped == std::round(snapped))
        return OrderedJson(int64_t(std::llround(snapped)));
    return OrderedJson(snapped);
}

double asDouble(const OrderedJson &v, double otherwise = 0)
{
    return v.is_number() ? v.get<double>() : otherwise;
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// An asset field also takes the asset dragged from the FileSystem panel onto it (the last
// item: the field's combo).
std::optional<OrderedJson> orDropped(std::optional<OrderedJson> picked, const OrderedJson &value, const char *type)
{
    if (ImGui::BeginDragDropTarget())
    {
        if (std::optional<std::string> name = asset_drag::accept(type); name && OrderedJson(*name) != value)
            picked = OrderedJson(*name);
        ImGui::EndDragDropTarget();
    }
    return picked;
}

} // namespace

void propertyNameCell(const CatalogMember &m, ImFont *font, ImU32 colour, ImFont *bold, const std::string &note)
{
    const auto vec = [](ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); };
    if (font)
        ImGui::PushFont(font, 0.0f);
    const std::string label = propertyLabel(m.name);
    {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
        const ImVec2 at{cursor.x, cursor.y + ImGui::GetStyle().FramePadding.y}; // level with the field's text
        ImGui::Dummy({width, h});
        ImGui::PushStyleColor(ImGuiCol_Text, vec(colour));
        ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), at, {at.x + width, at.y + h}, at.x + width,
                                  label.c_str(), nullptr, nullptr);
        ImGui::PopStyleColor();
    }
    if (font)
        ImGui::PopFont();
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        return;
    // As Godot's: the property as code names it, its type and default; then what it's for.
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
    ImGui::TextColored(vec(monitor_style::BOTTOM), "Property");
    ImGui::SameLine();
    if (bold)
        ImGui::PushFont(bold, 0.0f);
    ImGui::TextUnformatted(m.name.c_str());
    if (bold)
        ImGui::PopFont();
    const std::string type = m.type == "enum" ? m.enumName : m.type;
    if (!type.empty())
    {
        ImGui::SameLine(0, 0);
        ImGui::TextColored(vec(monitor_style::MUTED), ": %s = %s", type.c_str(),
                           m.defaultValue.is_null() ? "none" : compactJson(m.defaultValue).c_str());
    }
    if (!m.summary.empty())
        ImGui::TextUnformatted(m.summary.c_str());
    if (!note.empty())
        ImGui::TextColored(vec(monitor_style::BOTTOM), "%s", note.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

std::optional<OrderedJson> PropertyEditor::draw(const CatalogMember &m, const OrderedJson &value,
                                                const TypeCatalog &catalog, const InspectorChoices &choices)
{
    ImGui::SetNextItemWidth(-1);
    const std::string &t = m.type;
    if (t == "int" && m.layerFlags)
        return layerFlags(value, choices.layerNames, "Collision layers");
    if (t == "int" && m.meshLayerFlags)
        return layerFlags(value, choices.meshLayerNames, "Mesh layers");
    if (t == "int")
        return number(m, value, false, true);
    if (t == "fx12")
        return number(m, value, false, false);
    if (t == "angle")
        return number(m, value, true, false);
    if (t == "bool")
    {
        bool b = value.is_boolean() && value.get<bool>();
        if (editor_checkbox::draw("##v", &b))
            return OrderedJson(b);
        return std::nullopt;
    }
    if (t == "Vector2")
        return vector(value, 2, false);
    if (t == "Vector3")
        return vector(value, 3, false);
    if (t == "EulerAngles")
        return vector(value, 3, true);
    if (t == "Mesh")
        return pick(value, choices.meshes, choices.meshes, true);
    if (t == "Material")
        return pick(value, choices.materials, choices.materials, true);
    if (t == "CollisionMesh")
        return pick(value, choices.collisionMeshes, choices.collisionMeshes, true);
    if (t == "String" && m.screenLayer && !choices.screenLayers.empty())
        return pick(value, choices.screenLayers, choices.screenLayers, false);
    if (t == "String" && m.animation && !choices.animations.empty())
        return pick(value, choices.animations, choices.animations, true);
    if (t == "String" && m.bone && !choices.bones.empty())
        return pick(value, choices.bones, choices.bones, false);
    if (t == "String" && m.story)
        return pick(value, choices.stories, choices.stories, false);
    if (t == "String" && isLabelText(m, catalog) && !choices.stringKeys.empty())
        return text(value, m.multiline, &choices.stringKeys);
    if (t == "String")
        return text(value, m.multiline);
    if (t == "Color")
        return colour(value);
    if (t == "enum")
        if (const CatalogEnum *e = catalog.findEnum(m.enumName))
            return pick(value, e->values, e->values, false);
    if (t == "Texture")
        return orDropped(pick(value, choices.textures, choices.textures, true), value, asset_drag::TEXTURE);
    if (t == "Font")
        return orDropped(pick(value, choices.fonts, choices.fonts, true), value, asset_drag::FONT);
    if (t == "Sound")
        return orDropped(pick(value, choices.sounds, choices.sounds, true), value, asset_drag::SOUND);
    if (t == "Scene")
        return orDropped(pick(value, choices.scenes, choices.scenes, true), value, asset_drag::SCENE);
    if (t == "TileMap")
        return pick(value, choices.tileMaps, choices.tileMaps, true);
    if (t == "NodePath" && !choices.nodes.empty())
    {
        std::vector<std::string> paths, shown;
        for (const auto &[name, path] : choices.nodes)
        {
            shown.push_back(name + "   " + path);
            paths.push_back(path);
        }
        return pick(value, paths, shown, true);
    }
    return json(value); // PointList, anything new
}

std::optional<OrderedJson> PropertyEditor::number(const CatalogMember &m, const OrderedJson &value, bool angle,
                                                  bool integer)
{
    const ImGuiID id = ImGui::GetID("##v");
    const OrderedJson shown = pending_.count(id) ? pending_[id] : value;
    bool changed;
    if (integer)
    {
        int v = int(asDouble(shown));
        changed = m.hasRange ? ImGui::SliderInt("##v", &v, int(m.rangeMin), int(m.rangeMax))
                             : ImGui::DragInt("##v", &v, 0.2f);
        if (changed)
            pending_[id] = v;
    }
    else
    {
        float v = float(asDouble(shown));
        const char *format = angle ? "%.1f deg" : "%.3f";
        if (m.hasRange)
            changed = ImGui::SliderFloat("##v", &v, float(m.rangeMin), float(m.rangeMax), format);
        else
            changed = ImGui::DragFloat("##v", &v, angle ? 1.0f : 0.1f, 0, 0, format);
        if (changed && m.rangeStep > 0)
            v = float(m.rangeMin + std::round((v - m.rangeMin) / m.rangeStep) * m.rangeStep);
        if (changed)
            pending_[id] = angle ? OrderedJson(std::round(double(v) * 100) / 100) : fx12Value(v);
    }
    if (!ImGui::IsItemActive() && !ImGui::IsItemDeactivatedAfterEdit())
        pending_.erase(id); // let go without a change
    if (ImGui::IsItemDeactivatedAfterEdit() && pending_.count(id))
    {
        OrderedJson out = pending_[id];
        pending_.erase(id);
        if (out.is_number_float() && out.get<double>() == std::round(out.get<double>()))
            out = int64_t(std::llround(out.get<double>()));
        return out;
    }
    return std::nullopt;
}

// x above y, each with its letter in Godot's axis colours (x red, y green).
std::optional<OrderedJson> PropertyEditor::vector(const OrderedJson &value, int axes, bool angles)
{
    double v[3] = {0, 0, 0};
    if (value.is_array() && int(value.size()) == axes)
        for (int i = 0; i < axes; i++)
            v[i] = asDouble(value[size_t(i)]);
    // An angle keeps two decimals (as `number` does); a length, the nearest fx12.
    auto stored = [angles](double d) { return angles ? OrderedJson(std::round(d * 100) / 100) : fx12Value(d); };
    std::optional<OrderedJson> out;
    static const ImU32 AXIS[3] = {IM_COL32(0xF0, 0x5F, 0x5F, 0xFF), IM_COL32(0x79, 0xD6, 0x8C, 0xFF),
                                  IM_COL32(0x5F, 0x9C, 0xF0, 0xFF)};
    static const char *const NAME[3] = {"x", "y", "z"};
    for (int i = 0; i < axes; i++)
    {
        ImGui::PushID(i);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(AXIS[i]), "%s", NAME[i]);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        const ImGuiID id = ImGui::GetID("##c");
        float f = float(pending_.count(id) ? asDouble(pending_[id]) : v[i]);
        if (ImGui::DragFloat("##c", &f, angles ? 1.0f : 0.25f, 0, 0, angles ? "%.1f deg" : "%.2f"))
            pending_[id] = stored(f);
        if (!ImGui::IsItemActive() && !ImGui::IsItemDeactivatedAfterEdit())
            pending_.erase(id); // let go without a change
        if (ImGui::IsItemDeactivatedAfterEdit() && pending_.count(id))
        {
            OrderedJson all = OrderedJson::array();
            for (int k = 0; k < axes; k++)
                all.push_back(stored(v[k]));
            all[size_t(i)] = pending_[id];
            pending_.erase(id);
            out = all;
        }
        ImGui::PopID();
    }
    return out;
}

std::optional<OrderedJson> PropertyEditor::text(const OrderedJson &value, bool multiline,
                                                const std::vector<std::pair<std::string, std::string>> *keys)
{
    const ImGuiID id = ImGui::GetID("##v");
    if (ImGui::GetActiveID() != id)
        texts_[id] = value.is_string() ? value.get<std::string>() : "";
    std::string &s = texts_[id];

    // A Label's text: the keys the typed text matches (in the key or its text), those starting
    // with it first; Tab puts in the first. Not once the text is a key.
    std::vector<const std::pair<std::string, std::string> *> matches;
    const auto isKey = [&](const std::string &text) {
        return keys && std::binary_search(keys->begin(), keys->end(), std::pair<std::string, std::string>{text, ""},
                                          [](const auto &a, const auto &b) { return a.first < b.first; });
    };
    if (keys && ImGui::GetActiveID() == id && !s.empty() && !isKey(s))
    {
        for (const auto &k : *keys)
            if (containsNoCase(k.first, s) || containsNoCase(k.second, s))
                matches.push_back(&k);
        std::stable_sort(matches.begin(), matches.end(), [&](const auto *a, const auto *b) {
            const bool pa = a->first.compare(0, s.size(), s) == 0, pb = b->first.compare(0, s.size(), s) == 0;
            return pa && !pb;
        });
        if (matches.size() > 8)
            matches.resize(8);
    }

    // A box that wraps, as tall as its text (1 to 6 lines; it scrolls beyond). Enter ends
    // the edit; a new line is Ctrl+Enter (always Enter in a @multiline one, as Label text).
    const float wrapWidth = ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().FramePadding.x;
    const float textHeight = ImGui::CalcTextSize(s.empty() ? " " : s.c_str(), nullptr, false, std::max(wrapWidth, 1.0f)).y;
    const float lines = std::clamp(std::round(textHeight / ImGui::GetTextLineHeight()), multiline ? 2.0f : 1.0f, 6.0f);
    const float height = lines * ImGui::GetTextLineHeight() + 2 * ImGui::GetStyle().FramePadding.y;
    s.reserve(s.size() + 64);
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_WordWrap;
    if (!multiline)
        flags |= ImGuiInputTextFlags_CtrlEnterForNewLine | ImGuiInputTextFlags_EnterReturnsTrue;
    if (keys)
        flags |= ImGuiInputTextFlags_CallbackCompletion;
    KeyField field{&s, matches.empty() ? nullptr : &matches[0]->first};
    const bool enter =
        ImGui::InputTextMultiline("##v", s.data(), s.capacity() + 1, {-1, height}, flags, keyFieldCallback, &field);
    const bool edited = ImGui::IsItemDeactivatedAfterEdit(); // before what's drawn below it

    if (!matches.empty())
    {
        // Below the field, not taking the keyboard from it.
        ImGui::SetNextWindowPos({ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y});
        ImGui::BeginTooltip();
        for (size_t i = 0; i < matches.size(); i++)
        {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(i == 0 ? monitor_style::INK : monitor_style::MUTED), "%s",
                               matches[i]->first.c_str());
            ImGui::SameLine();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::FAINT), "%s", matches[i]->second.c_str());
        }
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::FAINT), "Tab: %s", matches[0]->first.c_str());
        ImGui::EndTooltip();
    }
    else if (keys && value.is_string() && ImGui::GetActiveID() != id)
    {
        // Under the field: a key's text in the canvas's language, or the build's complaint.
        const std::string current = value.get<std::string>();
        const auto it = std::lower_bound(keys->begin(), keys->end(), std::pair<std::string, std::string>{current, ""},
                                         [](const auto &a, const auto &b) { return a.first < b.first; });
        if (it != keys->end() && it->first == current)
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "= %s", it->second.c_str());
        else if (looksLikeStringKey(current))
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "not a key of strings.csv");
    }

    if (enter && !multiline)
    {
        ImGui::ClearActiveID(); // Enter: done, as a one-line field
        return OrderedJson(s);
    }
    if (edited)
        return OrderedJson(s);
    return std::nullopt;
}

std::optional<OrderedJson> PropertyEditor::colour(const OrderedJson &value)
{
    Color colour = Color::white();
    if (value.is_string())
        parseColor(value.get<std::string>(), colour);
    auto channel = [&](int c) { return float(c) / 31.0f; };
    // While the colour is the one this field last wrote, show the unrounded one the picker
    // made (else its hue and saturation, worked out from the rounded colour, jump).
    const ImGuiID id = ImGui::GetID("##v");
    auto edited = colours_.find(id);
    if (edited != colours_.end() && edited->second.rounded != colour)
    {
        colours_.erase(edited); // changed elsewhere (undo, another field)
        edited = colours_.end();
    }
    // Channels up to 2: overbright (Color::boost, the part above 1).
    float c[4] = {channel(colour.total(0)), channel(colour.total(1)), channel(colour.total(2)), colour.alpha / 255.0f};
    if (edited != colours_.end())
        std::copy(edited->second.rgba, edited->second.rgba + 4, c);
    if (ImGui::ColorEdit4("##v", c, ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_HDR))
    {
        // To the DS's 15-bit colour (and an 8-bit alpha), then back to the text a scene file
        // uses. Written at once: the picker is a popup, which the field's "done editing"
        // doesn't follow.
        auto total = [](float f) { return int(std::lround(std::clamp(f, 0.0f, 2.0f) * 31.0f)); };
        const Color rounded = Color::fromTotals(total(c[0]), total(c[1]), total(c[2]),
                                                uint8_t(std::lround(std::clamp(c[3], 0.0f, 1.0f) * 255.0f)));
        colours_[id] = EditedColour{{c[0], c[1], c[2], c[3]}, rounded};
        const OrderedJson out = colorText(rounded);
        if (out != value)
            return out;
    }
    return std::nullopt;
}

std::optional<OrderedJson> PropertyEditor::layerFlags(const OrderedJson &value,
                                                      const std::vector<std::string> &names, const char *tab)
{
    const uint32_t bits = uint32_t(int64_t(asDouble(value)));
    std::optional<OrderedJson> out;
    auto toggle = [&](int b) { out = OrderedJson(withLayerSwitched(bits, b)); };
    auto layerName = [&](int b) {
        return size_t(b) < names.size() ? names[size_t(b)] : std::string();
    };

    // Godot's grid: a cell a layer, in blocks of 4 x 2 (1-4 over 5-8, 9-12 over 13-16); the
    // chevron adds 17-32 below in the same shape. Its state is ImGui's, per field; it starts open
    // when one of those layers is on, so a set bit is never hidden.
    ImGuiStorage *storage = ImGui::GetStateStorage();
    const ImGuiID expandedId = ImGui::GetID("upper");
    const bool expanded = storage->GetBool(expandedId, (bits >> 16) != 0);

    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float pad = editor_metrics::inGroup(), blockGap = editor_metrics::inGroup();
    const float line = std::max(1.0f, editor_metrics::scaled(1)); // between cells
    const float side = ImGui::GetFrameHeight() * 0.8f;           // the column of the menu and chevron
    const float cellH = ImGui::GetFrameHeight();
    const int rows = expanded ? 4 : 2;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float cellW = std::max(ImGui::GetFontSize() * 1.2f,
                                 std::floor((width - 2 * pad - blockGap - side - pad) / 8));
    const float gridH = rows * cellH;
    const ImVec2 frameMax{at.x + width, at.y + gridH + 2 * pad};
    draw->AddRectFilled(at, frameMax, ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);

    for (int b = 0; b < (expanded ? 32 : 16); b++)
    {
        // Within its 16: the block (left or right), then row and column in the block.
        const int inSixteen = b % 16, block = inSixteen / 8, row = (inSixteen % 8) / 4 + (b / 16) * 2,
                  col = inSixteen % 4;
        const ImVec2 c0{at.x + pad + block * (4 * cellW + blockGap) + col * cellW, at.y + pad + row * cellH};
        ImGui::SetCursorScreenPos(c0);
        ImGui::PushID(b);
        if (ImGui::InvisibleButton("##cell", {cellW, cellH}))
            toggle(b);
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool on = bits & (1u << b);
        const ImU32 fill = on        ? ImGui::GetColorU32(ImGuiCol_CheckMark, hovered ? 0.85f : 1.0f)
                           : hovered ? ImGui::GetColorU32(ImGuiCol_ButtonHovered)
                                     : ImGui::GetColorU32(ImGuiCol_Button);
        draw->AddRectFilled(c0, {c0.x + cellW - line, c0.y + cellH - line}, fill);
        char number[4];
        std::snprintf(number, sizeof number, "%d", b + 1);
        const ImVec2 size = ImGui::CalcTextSize(number);
        draw->AddText({std::round(c0.x + (cellW - line - size.x) / 2), std::round(c0.y + (cellH - line - size.y) / 2)},
                      on ? monitor_style::BG : monitor_style::MUTED, number);
        if (hovered)
        {
            const std::string name = layerName(b);
            ImGui::SetTooltip("Layer %d%s%s", b + 1, name.empty() ? "" : ": ", name.c_str());
        }
    }

    // The side column: the menu of named layers on top, the chevron at the bottom.
    const float sideX = frameMax.x - pad - side;
    ImGui::SetCursorScreenPos({sideX, at.y + pad});
    const bool menuClicked = ImGui::InvisibleButton("##menu", {side, cellH});
    const bool menuHovered = ImGui::IsItemHovered();
    const ImU32 ink = menuHovered ? monitor_style::INK : monitor_style::MUTED;
    const float dot = std::max(1.5f, ImGui::GetFontSize() * 0.09f);
    for (int i = -1; i <= 1; i++)
        draw->AddCircleFilled({sideX + side / 2, at.y + pad + cellH / 2 + i * dot * 3}, dot, ink);
    if (menuHovered)
        ImGui::SetTooltip("Layers by name");
    if (menuClicked)
        ImGui::OpenPopup("layers");

    ImGui::SetCursorScreenPos({sideX, at.y + pad + gridH - cellH});
    if (ImGui::InvisibleButton("##more", {side, cellH}))
        storage->SetBool(expandedId, !expanded);
    const bool moreHovered = ImGui::IsItemHovered();
    if (moreHovered)
        ImGui::SetTooltip(expanded ? "Hide layers 17-32" : "Show layers 17-32");
    {
        // A small chevron, pointing down to open, up to close.
        const float s = ImGui::GetFontSize() * 0.22f;
        const ImVec2 m{sideX + side / 2, at.y + pad + gridH - cellH / 2};
        const float d = expanded ? -s / 2 : s / 2;
        const ImVec2 v[3] = {{m.x - s, m.y - d}, {m.x, m.y + d}, {m.x + s, m.y - d}};
        draw->AddPolyline(v, 3, moreHovered ? monitor_style::INK : monitor_style::FAINT, ImDrawFlags_None,
                          std::max(1.0f, editor_metrics::scaled(1.5f)));
    }

    // Reserve the grid's room in the row.
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, gridH + 2 * pad});

    if (ImGui::BeginPopup("layers"))
    {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED),
                           "Names: Project settings, %s", tab);
        for (int b = 0; b < 32; b++)
        {
            bool on = bits & (1u << b);
            const std::string name = layerName(b);
            char text[80];
            std::snprintf(text, sizeof text, "%2d  %s##%d", b + 1, name.empty() ? "" : name.c_str(), b);
            if (editor_checkbox::draw(text, &on))
                toggle(b);
        }
        ImGui::EndPopup();
    }
    return out;
}

std::optional<OrderedJson> PropertyEditor::pick(const OrderedJson &value, const std::vector<std::string> &names,
                                                const std::vector<std::string> &shown, bool allowNone)
{
    const std::string current = value.is_string() ? value.get<std::string>() : "";
    std::string preview = current.empty() ? "(none)" : current;
    ImGui::SetNextItemWidth(-1);
    std::optional<OrderedJson> out;
    if (ImGui::BeginCombo("##v", preview.c_str(), ImGuiComboFlags_HeightLarge))
    {
        if (names.size() > 8) // long lists: a search
        {
            if (ImGui::IsWindowAppearing())
            {
                filter_.clear();
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(-1);
            textInput("##filter", filter_, 0, "Search");
        }
        else if (ImGui::IsWindowAppearing())
            filter_.clear();
        if (allowNone && ImGui::Selectable("(none)", current.empty()))
            out = OrderedJson(nullptr);
        for (size_t i = 0; i < names.size(); i++)
        {
            if (!filter_.empty() && lower(shown[i]).find(lower(filter_)) == std::string::npos)
                continue;
            ImGui::PushID(int(i));
            if (ImGui::Selectable(shown[i].c_str(), names[i] == current))
                out = OrderedJson(names[i]);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (out && *out == value)
        out.reset(); // the same: nothing to write
    return out;
}

std::optional<OrderedJson> PropertyEditor::json(const OrderedJson &value)
{
    const ImGuiID id = ImGui::GetID("##v");
    if (ImGui::GetActiveID() != id)
        texts_[id] = value.is_null() ? "" : compactJson(value);
    textInput("##v", texts_[id]);
    if (!ImGui::IsItemDeactivatedAfterEdit())
        return std::nullopt;
    const OrderedJson parsed = OrderedJson::parse(texts_[id], nullptr, false);
    if (parsed.is_discarded())
        return std::nullopt; // not a value: the field goes back to what the file says
    return parsed;
}
